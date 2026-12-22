# 有界整数解析

C++20，包含 `<wjr/format/charconv.hpp>`，链接 `wjr::wjr`。
下例读取十进制记录的首个字段。只在分隔符和数字都正确时更新调用者的状态。

```cpp
#include <string_view>
#include <wjr/format/charconv.hpp>

bool read_key(std::string_view &input, unsigned &key) noexcept {
    if (input.empty())
        return false;
    unsigned value;
    const auto *last = input.data() + input.size();
    const auto result = wjr::from_chars(input.data(), last, value);
    if (!result || result.ptr == last || *result.ptr != ',')
        return false;
    key = value;
    input.remove_prefix(result.ptr - input.data() + 1);
    return true;
}
```

## 输入和结果

- 传入有效字符区间 `[first, last)` 和可写的非 bool 整数。默认十进制，
  第四个参数可以为运行时整数或 `wjr::integral_constant<unsigned, Base>{}`。
  支持 2 到 36 进制。字母不区分大小写。只允许有符号类型使用前导负号。
  不跳过空白、加号或进制前缀。遇到首个不匹配字节即停止。
- 默认字符转换参考 [C++ 工作草案整数 from_chars](https://eel.is/c++draft/charconv.from.chars)。
  返回 WJR 自有的 `from_chars_result<const char *>`。成功时写入结果，
  `ec` 为空，`ptr` 到达首个不匹配位置或末尾。没有匹配数字时返回
  `invalid_argument` 和原始起点，包括只读到负号的情况。越界时返回
  `result_out_of_range`，仍然扫描完整数字串。所有失败均保留原值。
- WJR 扩展还将无效进制报告为 `invalid_argument`，不消耗输入。
  第五个参数传入 `wjr::origin_converter` 时，只接受无符号输出，输入每个字节
  直接表示数字值，包括零值字节。数字必须小于进制。
- 操作不抛异常，不依赖零终止符、对齐或额外填充，不动态分配。扫描复杂度上界为
  输入长度的线性函数，额外空间为常数。接口不承诺常量求值。
  不检查错误的 `from_chars_unchecked` 和大整数、浮点解析有各自的独立契约。

## 快速路径

二进制忽略前导零后按有效位数判断溢出。十进制只有在完整八字节均有效且累加器可容纳时
才处理整块，分别归并两组四位数字。不足八个匹配数字时，短路径最多处理七位。
当已处理的十进制前缀全为零时，可以跳过后续完整的八字节零块。遇到非零数字或分隔符时仍按原位置解析。
累加采用无符号算术，写回前检查目标范围。十进制累加溢出后仍需定位首个不匹配的字节，
因此继续按八字节验证完整数字块，遇到不完整或含非数字的块时再逐字节检查。其他进制共用逐位检查。

`test/format/from_chars_integer.cpp` 覆盖全部进制、边界、终止位置和原始数字。
`all` 基准配置中的 `wjr_integer_parse` 对照标准库的二、十、十六进制路径，
并单独测量长度为 4、9、20、64 的全零十进制输入。
