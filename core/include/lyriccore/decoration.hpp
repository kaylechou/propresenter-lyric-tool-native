#pragma once
#include "lyriccore/layout_const.hpp"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>
namespace lyriccore {
// 装饰几何（预览/.pro/.pptx 共用同一公式，2026-12-16 用户细节要求）：
// 字体大小变化时，装饰括号「」之间的距离与「」本身大小（臂长、线宽、
// 与文本块间距）都要随字号/文本块等比变大变小，不只随画布缩放。
// 基准：720 高画布、歌词字号 100（2026-12-31）时 k=1（四角 L=150、
// 厚 5.333、上下外扩 30；横线长 900 厚 5 外扩 28；竖线厚 6.707）；
// 缩放因子 k = zhSize/(100*s)，s=canvasH/720，钳制 [0.4, 2.5] 防极端。
// 装饰尺寸基准统一取整首歌最长行/最大文本块（调用方传全歌最大宽高），
// 全歌各页一致不跳动；左右距离按文本实际宽包住文本块（gapH 随 k），
// 不压字（装饰行恒在文本块上下之外，左右恒在文本宽之外或画布边内）。
enum class DecorationKind { None, HorizontalLines, VerticalLine, Corners, Frame };
struct DecoRect {
  std::string name;
  double cx, cy;        // 视觉中心（画布坐标）
  double length;        // 视觉长（臂长）
  double thickness;     // 视觉厚（线宽）
  double rotation;      // .pro bounds 旋转角（横线 90、竖线 270/0）
  bool isFrame = false; // Frame：length=框宽、thickness=描边宽，cy/cx 为框中心，
                        // 框高见 DecoGeometry::frameH
};
struct DecoGeometry {
  std::vector<DecoRect> rects;
  double scaleK = 1;    // 字号缩放因子
  double arm = 0;       // 臂长（四角 L / 横线长 / 竖线长=块高）
  double thickness = 0; // 线宽
  double gapV = 0;      // 与文本块上下间距
  double gapH = 0;      // 与文本左右间距（四角/竖线）
  double left = 0, right = 0;      // 左右装饰 x（四角/Frame）
  double topRow = 0, bottomRow = 0;// 上下装饰 y
  double frameH = 0;
};
inline DecoGeometry computeDecoration(DecorationKind kind, double canvasW,
                                      double canvasH, double blockTop,
                                      double totalHeight, double zhSize,
                                      double textWidth) {
  DecoGeometry g;
  if (kind == DecorationKind::None) return g;
  // 异常输入净化（beta.8 装饰最终钳制）
  auto cl=[&](double v,double lo,double hi,double d){return std::isfinite(v)?std::clamp(v,lo,hi):d;};
  canvasW=cl(canvasW,320,16384,1280); canvasH=cl(canvasH,240,16384,720);
  blockTop=cl(blockTop,-canvasH,canvasH*2,0);
  totalHeight=cl(totalHeight,0,canvasH*2,0);
  zhSize=cl(zhSize,1,2000,kBaseZhSizeAt720); textWidth=cl(textWidth,0,canvasW*4,0);
  const double W = canvasW, H = canvasH, s = H / kCanvasBaseH;
  const double k = std::clamp(zhSize / (kBaseZhSizeAt720 * s), 0.4, 2.5);
  g.scaleK = k;
  const double bottom = blockTop + totalHeight;
  const double tw = textWidth > 0 ? textWidth : W - 140 * s;  // 实际宽，不钳制（防溢出靠 fitDecoration 缩字号）
  auto clampX = [&](double x) { return std::clamp(x, 10 * s, W - 10 * s); };
  switch (kind) {
    case DecorationKind::HorizontalLines: {
      g.arm = std::min(tw + 72 * s * k, W - 40 * s);  // 双直线长随整首歌最长行（调用方传全歌最大宽）
      g.thickness = 5 * s * k;
      g.gapV = 28 * s * k;
      g.topRow = std::max(g.thickness, blockTop - g.gapV);
      g.bottomRow = std::min(H - g.thickness, bottom + g.gapV);
      // 不压字：钳制后仍须在块外（块本身入画布时恒成立）
      g.topRow = std::min(g.topRow, blockTop - g.thickness);
      g.bottomRow = std::max(g.bottomRow, bottom + g.thickness);
      g.left = W / 2 - g.arm / 2; g.right = W / 2 + g.arm / 2;
      g.rects = {{"Upper Line", W / 2, g.topRow, g.arm, g.thickness, 90},
                 {"Upper Line", W / 2, g.bottomRow, g.arm, g.thickness, 90}};
      break;
    }
    case DecorationKind::VerticalLine: {
      g.arm = totalHeight;  // 竖线长=文本整块高（随字号走）
      g.thickness = 6.707 * s * k;
      g.gapH = 36 * s * k;
      g.left = clampX(W / 2 - tw / 2 - g.gapH);
      g.right = g.left;
      g.topRow = blockTop; g.bottomRow = bottom;
      g.rects = {{"Line", g.left, H / 2, g.arm, g.thickness, 270}};
      break;
    }
    case DecorationKind::Corners: {
      g.arm = 150 * s * k;
      g.thickness = 5.333 * s * k;
      g.gapV = 30 * s * k;
      g.gapH = 36 * s * k;
      g.left = clampX(W / 2 - tw / 2 - g.gapH);
      g.right = clampX(W / 2 + tw / 2 + g.gapH);
      g.arm = std::min(g.arm, (g.right - g.left) / 2);  // 两臂不相撞
      g.topRow = std::min(std::max(g.thickness, blockTop - g.gapV),
                          blockTop - g.thickness);
      g.bottomRow = std::max(std::min(H - g.thickness, bottom + g.gapV),
                             bottom + g.thickness);
      const double L = g.arm;
      g.rects = {
        {"Top Corner Line", g.left + L / 2, g.topRow, L, g.thickness, 90},
        {"Left Corner Line", g.left, g.topRow + L / 2, L, g.thickness, 0},
        {"Right Corner Line", g.right, g.bottomRow - L / 2, L, g.thickness, 0},
        {"Bottom Corner Line", g.right - L / 2, g.bottomRow, L, g.thickness, 90},
      };
      break;
    }
    case DecorationKind::Frame: {
      const double inset = 34 * s * k;  // 边框距离随字号
      g.thickness = 10 * s * k;         // 描边宽随字号
      g.gapV = g.gapH = inset;
      g.left = inset; g.right = W - inset;
      g.topRow = inset; g.bottomRow = H - inset;
      g.arm = W - 2 * inset; g.frameH = H - 2 * inset;
      g.rects = {{"Frame", W / 2, H / 2, g.arm, g.thickness, 0, true}};
      break;
    }
    case DecorationKind::None: break;
  }
  // 最终钳制：所有 rect 视觉范围入画布安全区，length/thickness 非负
  {
    const double safe = 2.0;
    g.arm = cl(g.arm, 0, std::max(W,H), 0);
    g.thickness = cl(g.thickness, 0, std::min(W,H)/2, 0);
    g.frameH = cl(g.frameH, 0, H, 0);
    g.left = cl(g.left, safe, W-safe, safe);
    g.right = cl(g.right, safe, W-safe, W-safe);
    g.topRow = cl(g.topRow, safe, H-safe, safe);
    g.bottomRow = cl(g.bottomRow, safe, H-safe, H-safe);
    for (auto& r : g.rects) {
      r.length = cl(r.length, 0, std::max(W,H), 0);
      r.thickness = cl(r.thickness, 0, std::min(W,H)/2, 0);
      const double hw = (r.rotation==90||r.isFrame)? r.length/2 : r.thickness/2;
      const double hh = r.isFrame? g.frameH/2 : (r.rotation==90? r.thickness/2 : r.length/2);
      r.cx = (hw*2 >= W-2*safe) ? W/2 : cl(r.cx, safe+hw, W-safe-hw, W/2);
      r.cy = (hh*2 >= H-2*safe) ? H/2 : cl(r.cy, safe+hh, H-safe-hh, H/2);
      if (r.isFrame) { r.length=std::min(r.length,W-2*safe); g.frameH=std::min(g.frameH,H-2*safe); g.arm=r.length; }
    }
  }
  return g;
}

// 防溢出（2026-12-16 用户以《所有的荣耀归于祢》为例）：字号 100 时在
// 「」里正好、160 会溢出——括号距离/位置以文本实际宽高为准动态外扩
// 包住文本，间距保持恒定视觉留白（gap 随 k）；外扩到画布安全边距仍
// 包不住时自动缩小字号到能包住为止，绝不溢出括号或画布。
struct DecoFit {
  DecoGeometry geometry;
  double zhSize = 0;      // 实际采用字号（可能已缩小）
  double blockTop = 0;    // 缩小后重新居中的块顶
  double totalHeight = 0; // 缩小后块高（按比例）
  double textWidth = 0;   // 缩小后文本宽（按比例）
  bool shrunk = false;
};
inline DecoFit fitDecoration(DecorationKind kind, double canvasW,
                             double canvasH, double blockTop,
                             double totalHeight, double zhSize,
                             double textWidth, double safeMargin = -1) {
  if (!std::isfinite(canvasW)||canvasW<=0) canvasW=1280;
  if (!std::isfinite(canvasH)||canvasH<=0) canvasH=720;
  if (!std::isfinite(blockTop)) blockTop=0;
  if (!std::isfinite(totalHeight)||totalHeight<0) totalHeight=0;
  if (!std::isfinite(zhSize)||zhSize<=0) zhSize=kBaseZhSizeAt720;
  if (!std::isfinite(textWidth)||textWidth<0) textWidth=0;
  const double s = canvasH / kCanvasBaseH;
  const double safe = safeMargin >= 0 ? safeMargin : 12 * s;
  DecoFit f;
  f.zhSize = zhSize; f.blockTop = blockTop;
  f.totalHeight = totalHeight; f.textWidth = textWidth;
  auto fits = [&](const DecoGeometry& g, double tw, double top, double tot) {
    if (kind == DecorationKind::Corners || kind == DecorationKind::VerticalLine) {
      if (g.left > canvasW / 2 - tw / 2) return false;   // 左括号压/进文本
      if (kind == DecorationKind::Corners &&
          g.right < canvasW / 2 + tw / 2) return false;  // 右括号包不住
      if (g.left < safe || g.right > canvasW - safe) return false;
    }
    if (kind == DecorationKind::Corners ||
        kind == DecorationKind::HorizontalLines) {
      if (g.topRow < safe || g.bottomRow > canvasH - safe) return false;
      if (g.topRow >= top || g.bottomRow <= top + tot) return false;
    }
    for (const auto& r : g.rects) {
      double hw = (r.rotation == 90 || r.isFrame) ? r.length / 2 : r.thickness / 2;
      double hh = r.isFrame ? g.frameH / 2
                  : (r.rotation == 90 ? r.thickness / 2 : r.length / 2);
      if (r.cx - hw < safe - 1e-9 || r.cx + hw > canvasW - safe + 1e-9 ||
          r.cy - hh < safe - 1e-9 || r.cy + hh > canvasH - safe + 1e-9)
        return false;
    }
    return true;
  };
  for (int iter = 0; iter < 200; ++iter) {
    f.geometry = computeDecoration(kind, canvasW, canvasH, f.blockTop,
                                   f.totalHeight, f.zhSize, f.textWidth);
    if (kind == DecorationKind::None || fits(f.geometry, f.textWidth,
                                            f.blockTop, f.totalHeight))
      break;
    const double factor = 0.98;  // 自动缩字号（文本宽/块高同比例）
    const double oldTot = f.totalHeight;
    f.zhSize *= factor; f.textWidth *= factor; f.totalHeight *= factor;
    f.blockTop += (oldTot - f.totalHeight) / 2;  // 保持整块居中
    f.shrunk = true;
  }
  return f;
}
// 全歌统一基准的纵向锚定（2026-12-16 样件疑点 2 修正）：装饰尺寸按
// 全歌最大块（basisH）统一，但纵向以本页文本块中心为中心对称展开，
// 不再锚在本页块顶——歌名页/单行页下括号不再远离文字贴画布底。
inline DecoFit fitDecorationCentered(DecorationKind kind, double canvasW,
                                     double canvasH, double pageTop,
                                     double pageHeight, double basisHeight,
                                     double zhSize, double textWidth) {
  const double decoTop = pageTop + pageHeight / 2 - basisHeight / 2;
  return fitDecoration(kind, canvasW, canvasH, decoTop, basisHeight,
                       zhSize, textWidth);
}
// 有左右括号/竖线时，文本可用宽须给括号+留白+安全边距让位，
// 导出 fitLineSize 用此宽缩字号，保证文字不溢出括号。
inline double decorationTextBoxWidth(DecorationKind kind, double canvasW,
                                     double canvasH, double zhSize) {
  if (!std::isfinite(canvasW)||canvasW<=0) canvasW=1280;
  if (!std::isfinite(canvasH)||canvasH<=0) canvasH=720;
  if (!std::isfinite(zhSize)||zhSize<=0) zhSize=kBaseZhSizeAt720;
  const double s = canvasH / kCanvasBaseH;
  if (kind != DecorationKind::Corners && kind != DecorationKind::VerticalLine)
    return canvasW - 140 * s;
  const double k = std::clamp(zhSize / (kBaseZhSizeAt720 * s), 0.4, 2.5);
  const double reserve = 12 * s + 36 * s * k;  // 安全边距+恒定视觉留白
  return std::max(100 * s, canvasW - 2 * reserve);
}
}  // namespace lyriccore
