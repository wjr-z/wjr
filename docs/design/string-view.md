# 借用字符串的解析操作

只需要视图操作时包含 `<wjr/string_view.hpp>`。已有的 `<wjr/string.hpp>` 仍提供
`starts_with`、`ends_with` 和下列接口。新头只依赖 C++20 标准库，可直接使用 `wjr::config`。

```cpp
#include <wjr/string_view.hpp>

constexpr bool has_mode(std::string_view line, std::string_view expected) {
    if (!wjr::consume_prefix(line, "opt:") || !wjr::consume_suffix(line, ";"))
        return false;
    auto fields = wjr::split_once(line, '=');
    return fields && fields->first == "mode" && fields->second == expected;
}

static_assert(has_mode("opt:mode=fast;", "fast"));
```

- 每次消费操作成功时仅缩短传入的视图，失败时保留其地址和长度。空前缀和空后缀匹配成功且不前进，不能单独用作循环继续的条件。
- 示例按值接收视图。多步解析中某一步失败时，调用方的视图仍然保持原样。
- `split_once` 查找首个分隔字符。没有分隔符时返回 `std::nullopt`，首尾的空字段和后续分隔符均保留。例如 `"a=b=c"` 得到 `"a"` 和 `"b=c"`。
- 返回值保留字符类型和字符特征。两个字段均借用原始存储，不创建字符串或延长源的寿命。源被销毁或重新分配后不能再访问字段。
- 含零字节的输入请传入带长度的视图。字面量作为前缀或后缀直接传入时遵循以零结尾的字符串转换规则。

## 约束与复杂度

这三个函数是 WJR 扩展。消费操作遵循 [C++ 工作草案的视图缩短规则](https://eel.is/c++draft/string.view.modifiers)，只在匹配成功时按匹配长度缩短视图。
输入由 `std::basic_string_view<CharT, Traits>` 推导字符类型和特征。消费要求可修改的视图左值，匹配参数可转换为同类型视图。拆分的分隔符可转换为单个 `CharT`。
所有操作均为 `constexpr` 和 `noexcept`，要求字符特征符合标准要求。实参转换的开销和异常发生在调用之前。
前后缀匹配至多比较匹配串长度个字符，拆分对输入长度呈线性上界。三者仅需常数额外空间，无动态分配。
