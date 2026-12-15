# 分隔字段和 ASCII 空白

单独包含 `<wjr/string_fields.hpp>` 即可使用，C++20 消费者可链接 `wjr::config`。

```cpp
#include <wjr/string_fields.hpp>

constexpr std::size_t count_nonempty(std::string_view input) {
    std::size_t count = 0;
    for (auto field : wjr::split_view(input, ','))
        count += !wjr::trim_ascii(field).empty();
    return count;
}

static_assert(count_nonempty("a, ,b,") == 2);
```

## 接口和寿命

- `wjr::split_view<CharT, Traits>` 接收显式的 `std::basic_string_view<CharT, Traits>` 和一个分隔字符。
  支持类型推导。用带长度的视图处理内嵌零。分隔符可以是零字符。
- 参照 [C++ split_view](https://eel.is/c++draft/range.split.view) 的前向遍历模型。
  这个 WJR 扩展针对单字符分隔，解引用直接返回保留字符类型和特征的字符串视图。
  保留首尾及连续分隔符之间的空字段。**空输入产生一个空字段**。
  每次遍历的字段数等于分隔符个数加一。没有转义、引号或自动裁剪规则。
- const 视图可重复遍历。迭代器独立记录当前位置，可在视图对象销毁后继续遍历，
  符合[借用范围](https://eel.is/c++draft/range.range)的寿命约定。底层存储须在访问期间有效，
  遍历时不能改变其内容。返回字段只借用字符存储，不能延长其寿命。
- `wjr::trim_ascii` 接受显式 `std::string_view`，移除两端的 ASCII 空格及 0x09 至 0x0D，
  不解释区域设置或 Unicode 空白。全空白输入返回指向原末尾的空视图。
  操作只检查边缘和相邻的首个非空白字节。

## 成本与边界

构造时扫描到第一处分隔符所在的块或末尾。`begin()`、`end()`、迭代器复制和解引用为常数时间。
一次递增可能扫描到输入末尾，完整遍历总时间为线性。操作均不抛异常，占常数额外空间，无动态分配。

默认 char 特征在 SSE2 可用时读取完整的 32 字节块，将两次 16 字节比较的结果合为位掩码。
每次递增只消耗一个分隔符。尾部逐字节读取，不要求对齐或末尾填充。
常量求值、非 SSE2 平台、其他字符和自定义特征保留视图的查找语义。

`test/string_fields.cpp` 检查每个半块的全部分隔符掩码、非对齐尾部、迭代器复制和自定义特征。
`all` 配置的 `wjr_string_fields` 对照逐字节循环、反复 find 和视图遍历。
对只有几个字符的输入和全部为分隔符的输入，专门的逐字节循环可能更快。
