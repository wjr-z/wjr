# 有界文本写入

`<wjr/text_writer.hpp>` 提供 `wjr::text_writer`。它借用一段连续的可写字符存储，
适合在栈缓冲区或已分配空间中逐段生成日志、协议字段等文本。纯文本写入只需 C++20 和 `wjr::config`。
整数扩展按需包含 `<wjr/format/append_integer.hpp>` 并链接 `wjr::wjr`。

```cpp
#include <wjr/format/append_integer.hpp>

std::string_view format_id(std::span<char> storage, unsigned id) {
    wjr::text_writer out(storage);
    if (!out.try_append("id=") || !wjr::try_append_integer<16>(out, id) ||
        !out.try_push_back('\n'))
        return {};
    return out.written();
}
```

## 契约

- 构造时长度为零，不初始化缓冲区。写入器不拥有存储，不允许复制或转移。
  存储必须在写入器和所有返回视图的使用期内有效。写入器不追加零终止符。
- `size()` 和 `remaining()` 分别返回已提交的长度和剩余容量。
  `written()` 返回当前前缀的借用视图。它的长度固定，内容仍然引用原存储。
- 写入函数均返回 `bool`。成功时一次提交本次写入，空间不足时返回 `false`，
  长度和已提交前缀保持不变。之前成功的调用不会回滚，可以继续尝试更短的输出。
  **整数或回调写入失败后，未提交区域的内容未指定**，不要将整个缓冲区作为结果发送。
- `try_append` 接收 `std::string_view`，允许重叠，空输入总是成功。文本有内嵌零时传入显式长度。
  `try_push_back` 写入一个字符。两者均支持 C++20 常量求值。
- `try_append_with(producer)` 将尚未提交的 `std::span<char>` 传给回调，空区间也调用一次。
  回调按值返回 `std::size_t` 类型的实际写入量。返回 `std::string_view::npos` 或超过容量时失败。
  回调只能在给定范围内写入，须初始化提交的所有字节，不能保存该范围或重入写入器。
  回调抛出的异常会传播，长度不变。调用不抛异常时，该操作也不抛异常。
- `wjr::try_append_integer<Base>` 将进制作为模板参数，默认十进制，支持 2 至 36。
  输入为不宽于 `unsigned long long` 的非 bool 整型，字符按整数值格式化。
  遵循 [C++ 整数 to_chars 的数字表示](https://eel.is/c++draft/charconv.to.chars)，
  小写字母、无进制前缀、负值有负号。WJR 扩展将空间不足映射到布尔返回值。
  运行时的 2、4、8、10、16、32 进制复用 WJR 转换，其他进制走标准库。
  当 `__cpp_lib_constexpr_charconv >= 202207L` 时常量求值使用标准库整数转换。
- 查询和单字符写入为常数时间，文本和整数写入的时间上界分别与输入长度、数字位数成正比。
  写入器只记录目标范围和位置，不动态分配，不创建中间字符串。实参构造发生在调用前。

## 验证

`test/format/text_writer.cpp` 覆盖重叠、容量边界、有符号最小值、失败后继续写入、回调异常和常量求值。
`all` 基准配置下的 `wjr_text_record` 对照手写标准库、直接 WJR 和写入器三种方式，
写入相同的键、等号、整数和换行。9 字节用例用于观测空间不足的路径。
