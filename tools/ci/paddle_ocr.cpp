// paddle_ocr.cpp — 随包增强识别 CLI：PP-OCRv4 mobile（ONNX 转换版）
// + ONNX Runtime 离线推理。CI 编译后随包分发（Win ocr/paddle/、
// Mac ocr/bin/ + ocr/lib/libonnxruntime），运行时零网络。
//
// 契约（core PaddleCliOcrEngine）：
//   paddle_ocr --image <图> --model-dir <目录> --lang <语言>
//   成功退出码 0、stdout 纯文本（每行一条）；失败非 0、stderr 原因。
//   paddle_ocr --version 打印版本（CI 冒烟）。
//
// 模型（钉版+sha256 见 fetch_paddle_ocr.py / build.yml env）：
//   ch_PP-OCRv4_det_infer.onnx（DBNet 检测，RapidOCR ONNX 转换，
//   源头 PaddleOCR PP-OCRv4 mobile，Apache-2.0）
//   ch_PP-OCRv4_rec_infer.onnx（CRNN+CTC 识别）
//   ppocr_keys_v1.txt（字典，6622 字 + blank + 空格）
// 如实说明：这不是 PaddlePaddle 完整运行时（体积/双平台打包不可行），
// 是 PaddleOCR 官方模型权重的 ONNX 形式 + ONNX Runtime 推理，
// 前后处理按 PaddleOCR DBNet/CTC 口径在本文件实现（轴对齐框，
// 不做旋转框透视矫正；倾斜谱面效果弱于完整 PaddleOCR 管线）。
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <queue>
#include <string>
#include <vector>

#include "onnxruntime_cxx_api.h"

namespace {

struct Image {
  int w = 0, h = 0;
  std::vector<unsigned char> rgb;  // w*h*3
};

bool loadImage(const std::string& path, Image* out, std::string* err) {
#ifdef _WIN32
  // Windows 窄路径按 ANSI 解，中文路径会打不开：转宽字符用 stb 的
  // 文件接口（stbi_load_from_file 需要 FILE*，_wfopen 打开）。
  int n = MultiByteToWideChar(CP_UTF8, 0, path.data(),
                              static_cast<int>(path.size()), nullptr, 0);
  std::wstring wpath(static_cast<size_t>(n > 0 ? n : 0), L'\0');
  if (n > 0)
    MultiByteToWideChar(CP_UTF8, 0, path.data(),
                        static_cast<int>(path.size()), &wpath[0], n);
  FILE* f = _wfopen(wpath.c_str(), L"rb");
  if (!f) { *err = "cannot open image: " + path; return false; }
  int comp = 0;
  unsigned char* data = stbi_load_from_file(f, &out->w, &out->h, &comp, 3);
  std::fclose(f);
#else
  int comp = 0;
  unsigned char* data = stbi_load(path.c_str(), &out->w, &out->h, &comp, 3);
#endif
  if (!data) {
    *err = std::string("cannot decode image: ") +
           (stbi_failure_reason() ? stbi_failure_reason() : path);
    return false;
  }
  out->rgb.assign(data, data + static_cast<size_t>(out->w) * out->h * 3);
  stbi_image_free(data);
  return out->w > 0 && out->h > 0;
}

// 双线性缩放（RGB）。
Image resizeBilinear(const Image& src, int dw, int dh) {
  Image dst;
  dst.w = dw; dst.h = dh;
  dst.rgb.resize(static_cast<size_t>(dw) * dh * 3);
  for (int y = 0; y < dh; ++y) {
    double sy = (y + 0.5) * src.h / dh - 0.5;
    int y0 = std::max(0, static_cast<int>(std::floor(sy)));
    int y1 = std::min(src.h - 1, y0 + 1);
    double fy = std::min(1.0, std::max(0.0, sy - y0));
    for (int x = 0; x < dw; ++x) {
      double sx = (x + 0.5) * src.w / dw - 0.5;
      int x0 = std::max(0, static_cast<int>(std::floor(sx)));
      int x1 = std::min(src.w - 1, x0 + 1);
      double fx = std::min(1.0, std::max(0.0, sx - x0));
      for (int c = 0; c < 3; ++c) {
        auto px = [&](int xx, int yy) {
          return src.rgb[(static_cast<size_t>(yy) * src.w + xx) * 3 + c];
        };
        double v = px(x0, y0) * (1 - fx) * (1 - fy) + px(x1, y0) * fx * (1 - fy) +
                   px(x0, y1) * (1 - fx) * fy + px(x1, y1) * fx * fy;
        dst.rgb[(static_cast<size_t>(y) * dw + x) * 3 + c] =
            static_cast<unsigned char>(std::lround(v));
      }
    }
  }
  return dst;
}

struct Box { int x0, y0, x1, y1; float score; };

// DBNet 后处理（轴对齐简化版）：概率图二值化 -> 连通域 -> 外接矩形
// -> 按 unclip 比例外扩。PaddleOCR 原管线用旋转最小外接矩形+透视
// 裁剪；歌谱图片基本正放，轴对齐框足够，倾斜大时降级 tesseract。
std::vector<Box> detectBoxes(Ort::Session& det, const Image& img) {
  const int kLimitSide = 960;  // PaddleOCR det limit_side_len 默认口径
  double scale = 1.0;
  int longest = std::max(img.w, img.h);
  if (longest > kLimitSide) scale = static_cast<double>(kLimitSide) / longest;
  int dw = std::max(32, static_cast<int>(std::round(img.w * scale / 32)) * 32);
  int dh = std::max(32, static_cast<int>(std::round(img.h * scale / 32)) * 32);
  Image small = (dw == img.w && dh == img.h) ? img : resizeBilinear(img, dw, dh);
  // PaddleOCR det 预处理：/255 后 ImageNet mean/std（RGB 序）。
  const float mean[3] = {0.485f, 0.456f, 0.406f};
  const float stdv[3] = {0.229f, 0.224f, 0.225f};
  std::vector<float> input(static_cast<size_t>(3) * dw * dh);
  for (int y = 0; y < dh; ++y)
    for (int x = 0; x < dw; ++x)
      for (int c = 0; c < 3; ++c) {
        float v = small.rgb[(static_cast<size_t>(y) * dw + x) * 3 + c] / 255.0f;
        input[(static_cast<size_t>(c) * dh + y) * dw + x] = (v - mean[c]) / stdv[c];
      }
  Ort::MemoryInfo mem = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
  std::vector<int64_t> shape = {1, 3, dh, dw};
  Ort::Value tensor = Ort::Value::CreateTensor<float>(
      mem, input.data(), input.size(), shape.data(), shape.size());
  Ort::AllocatorWithDefaultOptions alloc;
  auto inName = det.GetInputNameAllocated(0, alloc);
  auto outName = det.GetOutputNameAllocated(0, alloc);
  const char* inNames[] = {inName.get()};
  const char* outNames[] = {outName.get()};
  auto outputs = det.Run(Ort::RunOptions{nullptr}, inNames, &tensor, 1,
                         outNames, 1);
  auto info = outputs[0].GetTensorTypeAndShapeInfo();
  std::vector<int64_t> os = info.GetShape();  // [1,1,H,W]
  if (os.size() != 4) return {};
  int oh = static_cast<int>(os[2]), ow = static_cast<int>(os[3]);
  const float* prob = outputs[0].GetTensorData<float>();
  const float kThresh = 0.3f;      // DB thresh
  const float kBoxThresh = 0.5f;   // DB box_thresh（域内平均概率）
  std::vector<char> bin(static_cast<size_t>(ow) * oh, 0);
  for (size_t i = 0; i < bin.size(); ++i) bin[i] = prob[i] > kThresh ? 1 : 0;
  std::vector<char> seen(bin.size(), 0);
  std::vector<Box> boxes;
  const double sx = static_cast<double>(img.w) / ow;
  const double sy = static_cast<double>(img.h) / oh;
  std::queue<int> q;
  for (int start = 0; start < ow * oh; ++start) {
    if (!bin[start] || seen[start]) continue;
    int minX = ow, maxX = 0, minY = oh, maxY = 0, count = 0;
    double sum = 0;
    q.push(start); seen[start] = 1;
    while (!q.empty()) {
      int cur = q.front(); q.pop();
      int cx = cur % ow, cy = cur / ow;
      minX = std::min(minX, cx); maxX = std::max(maxX, cx);
      minY = std::min(minY, cy); maxY = std::max(maxY, cy);
      sum += prob[cur]; ++count;
      const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
      for (int d = 0; d < 4; ++d) {
        int nx = cx + dx[d], ny = cy + dy[d];
        if (nx < 0 || ny < 0 || nx >= ow || ny >= oh) continue;
        int ni = ny * ow + nx;
        if (bin[ni] && !seen[ni]) { seen[ni] = 1; q.push(ni); }
      }
    }
    if (count < 8) continue;
    float avg = static_cast<float>(sum / count);
    if (avg < kBoxThresh) continue;
    // unclip 外扩（PaddleOCR ratio 1.5 的面积口径近似为边距）：
    // 边距 = 面积 * ratio / 周长（DB unclip 公式），夹到合理范围。
    double bw = maxX - minX + 1, bh = maxY - minY + 1;
    double dist = bw * bh * 1.5 / (2.0 * (bw + bh));
    Box b;
    b.x0 = std::max(0, static_cast<int>((minX - dist) * sx));
    b.y0 = std::max(0, static_cast<int>((minY - dist) * sy));
    b.x1 = std::min(img.w - 1, static_cast<int>((maxX + 1 + dist) * sx));
    b.y1 = std::min(img.h - 1, static_cast<int>((maxY + 1 + dist) * sy));
    b.score = avg;
    if (b.x1 - b.x0 >= 4 && b.y1 - b.y0 >= 4) boxes.push_back(b);
  }
  // 阅读序：先按行带（y 中心容差取框高一半）再按 x，与 PaddleOCR
  // sorted_boxes 同口径的简化版。
  std::sort(boxes.begin(), boxes.end(), [](const Box& a, const Box& b) {
    int ca = (a.y0 + a.y1) / 2, cb = (b.y0 + b.y1) / 2;
    int tol = std::max(4, std::min(a.y1 - a.y0, b.y1 - b.y0) / 2);
    if (std::abs(ca - cb) > tol) return ca < cb;
    return a.x0 < b.x0;
  });
  return boxes;
}

std::vector<std::string> loadKeys(const std::string& path) {
  std::vector<std::string> keys;
  std::ifstream in(path, std::ios::binary);
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    keys.push_back(line);
  }
  return keys;
}

// CRNN+CTC 贪心解码。字典口径：index0=blank，1..N=ppocr_keys，
// N+1=空格（PaddleOCR use_space_char）。
std::string recognizeBox(Ort::Session& rec, const Image& img, const Box& box,
                         const std::vector<std::string>& keys) {
  int cw = box.x1 - box.x0 + 1, ch = box.y1 - box.y0 + 1;
  Image crop;
  crop.w = cw; crop.h = ch;
  crop.rgb.resize(static_cast<size_t>(cw) * ch * 3);
  for (int y = 0; y < ch; ++y)
    std::memcpy(&crop.rgb[static_cast<size_t>(y) * cw * 3],
                &img.rgb[(static_cast<size_t>(box.y0 + y) * img.w + box.x0) * 3],
                static_cast<size_t>(cw) * 3);
  const int kRecH = 48;  // PP-OCRv4 rec 输入高
  int rw = std::max(16, static_cast<int>(std::round(
                            static_cast<double>(cw) * kRecH / ch)));
  rw = std::min(rw, 3200);
  Image small = resizeBilinear(crop, rw, kRecH);
  std::vector<float> input(static_cast<size_t>(3) * rw * kRecH);
  for (int y = 0; y < kRecH; ++y)
    for (int x = 0; x < rw; ++x)
      for (int c = 0; c < 3; ++c) {
        float v = small.rgb[(static_cast<size_t>(y) * rw + x) * 3 + c] / 255.0f;
        input[(static_cast<size_t>(c) * kRecH + y) * rw + x] = (v - 0.5f) / 0.5f;
      }
  Ort::MemoryInfo mem = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
  std::vector<int64_t> shape = {1, 3, kRecH, rw};
  Ort::Value tensor = Ort::Value::CreateTensor<float>(
      mem, input.data(), input.size(), shape.data(), shape.size());
  Ort::AllocatorWithDefaultOptions alloc;
  auto inName = rec.GetInputNameAllocated(0, alloc);
  auto outName = rec.GetOutputNameAllocated(0, alloc);
  const char* inNames[] = {inName.get()};
  const char* outNames[] = {outName.get()};
  auto outputs = rec.Run(Ort::RunOptions{nullptr}, inNames, &tensor, 1,
                         outNames, 1);
  auto info = outputs[0].GetTensorTypeAndShapeInfo();
  std::vector<int64_t> os = info.GetShape();  // [1,T,C]
  if (os.size() != 3) return "";
  int steps = static_cast<int>(os[1]), classes = static_cast<int>(os[2]);
  const float* logits = outputs[0].GetTensorData<float>();
  std::string text;
  int prev = 0;
  for (int t = 0; t < steps; ++t) {
    const float* row = logits + static_cast<size_t>(t) * classes;
    int best = 0;
    for (int c = 1; c < classes; ++c)
      if (row[c] > row[best]) best = c;
    if (best != 0 && best != prev) {
      if (best >= 1 && best <= static_cast<int>(keys.size()))
        text += keys[best - 1];
      else if (best == static_cast<int>(keys.size()) + 1)
        text += ' ';
    }
    prev = best;
  }
  return text;
}

#ifdef _WIN32
std::wstring widen(const std::string& utf8) {
  int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(),
                              static_cast<int>(utf8.size()), nullptr, 0);
  std::wstring w(static_cast<size_t>(n > 0 ? n : 0), L'\0');
  if (n > 0)
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(),
                        static_cast<int>(utf8.size()), &w[0], n);
  return w;
}
#endif

}  // namespace

int main(int argc, char** argv) {
  std::string image, modelDir, lang;
  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    auto next = [&]() { return i + 1 < argc ? argv[++i] : ""; };
    if (a == "--version") {
      std::printf("paddle_ocr 1.1.0 (PP-OCRv4 mobile ONNX + ONNX Runtime %s)\n",
                  Ort::GetVersionString().c_str());
      return 0;
    } else if (a == "--image") image = next();
    else if (a == "--model-dir") modelDir = next();
    else if (a == "--lang") lang = next();
  }
  if (image.empty() || modelDir.empty()) {
    std::fprintf(stderr, "usage: paddle_ocr --image <img> --model-dir <dir> [--lang <lang>]\n");
    return 2;
  }
  (void)lang;  // ch 模型中英合一，语言参数仅契约兼容
  Image img;
  std::string err;
  if (!loadImage(image, &img, &err)) {
    std::fprintf(stderr, "%s\n", err.c_str());
    return 1;
  }
  auto join = [&](const char* name) {
    std::string p = modelDir;
    if (!p.empty() && p.back() != '/' && p.back() != '\\') p += '/';
    return p + name;
  };
  try {
    Ort::Env env(ORT_LOGGING_LEVEL_WARNING, "paddle_ocr");
    Ort::SessionOptions opts;
    opts.SetIntraOpNumThreads(4);
    opts.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
#ifdef _WIN32
    Ort::Session det(env, widen(join("ch_PP-OCRv4_det_infer.onnx")).c_str(), opts);
    Ort::Session rec(env, widen(join("ch_PP-OCRv4_rec_infer.onnx")).c_str(), opts);
#else
    Ort::Session det(env, join("ch_PP-OCRv4_det_infer.onnx").c_str(), opts);
    Ort::Session rec(env, join("ch_PP-OCRv4_rec_infer.onnx").c_str(), opts);
#endif
    std::vector<std::string> keys = loadKeys(join("ppocr_keys_v1.txt"));
    if (keys.empty()) {
      std::fprintf(stderr, "ppocr_keys_v1.txt missing/empty in %s\n",
                   modelDir.c_str());
      return 1;
    }
    std::vector<Box> boxes = detectBoxes(det, img);
    bool first = true;
    for (const Box& box : boxes) {
      std::string line = recognizeBox(rec, img, box, keys);
      // 去首尾空格（CTC 空格类常在行首尾多出）
      size_t b = line.find_first_not_of(' ');
      size_t e = line.find_last_not_of(' ');
      if (b == std::string::npos) continue;
      line = line.substr(b, e - b + 1);
      if (!first) std::printf("\n");
      std::printf("%s", line.c_str());
      first = false;
    }
    if (!first) std::printf("\n");
    return 0;  // 没检出文字也退 0 空输出，core 按无文字降级文案处理
  } catch (const Ort::Exception& e) {
    std::fprintf(stderr, "onnxruntime error: %s\n", e.what());
    return 1;
  }
}
