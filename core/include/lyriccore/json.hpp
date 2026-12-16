#pragma once
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>
namespace lyriccore {
// 最小 JSON 基础设施（ARCHITECTURE.md §8-C4 解耦）：原住 library.hpp，
// 现独立成模块，library/settings/services 改 include 本头；名字与命名空间
// 不变（lyriccore::JsonValue/parseJson/stringifyJson/IdGen），公开 API 兼容。
// core 零第三方依赖：UTF-8、保序对象、数字保真（numberRaw 原样写回）。
// ---- 最小 JSON 值 -------------------------------------------------------
// object 保序（vector<pair>）；number 另存原始词面 numberRaw，解析后原样
// 写回（如 1.50 不变 1.5），numberValue 供数值比较/清洗。titleStyles 内部
// 形状未核实（§5），靠 JsonValue 子树保真保留，不逐字段建模。
struct JsonValue {
  enum class Type { Null, Bool, Number, String, Array, Object };
  Type type = Type::Null;
  bool boolValue = false;
  double numberValue = 0;
  std::string numberRaw;  // 非空时序列化原样输出；手工构造的数字为空
  std::string stringValue;
  std::vector<JsonValue> arrayValue;
  std::vector<std::pair<std::string, JsonValue>> objectValue;

  JsonValue() = default;
  JsonValue(std::nullptr_t) {}
  JsonValue(bool v) : type(Type::Bool), boolValue(v) {}
  JsonValue(int v) : type(Type::Number), numberValue(v) {}
  JsonValue(unsigned int v) : type(Type::Number), numberValue(v) {}
  JsonValue(long v) : type(Type::Number), numberValue(static_cast<double>(v)) {}
  JsonValue(long long v) : type(Type::Number), numberValue(static_cast<double>(v)) {}
  JsonValue(unsigned long v)
      : type(Type::Number), numberValue(static_cast<double>(v)) {}
  JsonValue(unsigned long long v)
      : type(Type::Number), numberValue(static_cast<double>(v)) {}
  JsonValue(double v) : type(Type::Number), numberValue(v) {}
  JsonValue(const char* v) : type(Type::String), stringValue(v ? v : "") {}
  JsonValue(std::string v) : type(Type::String), stringValue(std::move(v)) {}
  static JsonValue makeArray(std::vector<JsonValue> v = {});
  static JsonValue makeObject(
      std::vector<std::pair<std::string, JsonValue>> v = {});

  bool isNull() const { return type == Type::Null; }
  bool isBool() const { return type == Type::Bool; }
  bool isNumber() const { return type == Type::Number; }
  bool isString() const { return type == Type::String; }
  bool isArray() const { return type == Type::Array; }
  bool isObject() const { return type == Type::Object; }
  // 对象按 key 查找（首个命中）；非对象/缺失返回 nullptr。
  const JsonValue* find(const std::string& key) const;
  JsonValue* find(const std::string& key);
  // 对象写 key：已存在则原位替换（保序），否则追加；非对象先转对象。
  void set(const std::string& key, JsonValue value);
};
bool operator==(const JsonValue& a, const JsonValue& b);
bool operator!=(const JsonValue& a, const JsonValue& b);

// 解析 JSON 文本（严格语法；容忍 UTF-8 BOM；重复 key 后值覆盖、位置取首个，
// 同 JS 对象语义；孤立代理对 \uD83D 无对应字符，替换为 U+FFFD）。
// 失败返回 nullopt 并（若给了 error）写入中文错误说明。
std::optional<JsonValue> parseJson(const std::string& text,
                                   std::string* error = nullptr);
// 序列化：indent>=0 为每级空格数（Electron 导出用 2，同 JSON.stringify(x,null,2)，
// 空数组/对象写 []/{}）；indent<0 为紧凑单行。字符串只转义必需字符，
// 非 ASCII 原样输出 UTF-8 字节。
std::string stringifyJson(const JsonValue& value, int indent = 2);

// JS Number::toString 近似（整数无小数点、[1e-6,1e21) 十进制、其外
// 科学计数，最短往返）：JSON 序列化与歌库 JS 语义清洗共用。
std::string formatJsNumber(double v);

// id 生成回调（注入以便测试确定性）：返回完整 id，如 "cat-1"/"song-1"。
// 不注入时按 Electron 形态生成 "cat"/"song"+时间36进制+随机6位36进制；
// 回调返回空串时回退默认生成，返回与已有 id 冲突时重试/加后缀保唯一。
using IdGen = std::function<std::string()>;

}  // namespace lyriccore
