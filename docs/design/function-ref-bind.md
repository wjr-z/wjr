# function_ref 绑定首个参数

`<wjr/functional.hpp>` 提供 C++20 的 `wjr::function_ref`。使用已安装的
`wjr::config` 即可编译下面的例子。目标函数在编译期确定，对象在运行时传入。

```cpp
#include <wjr/functional.hpp>

struct counter {
    int value = 0;
    int add(int n) & noexcept { return value += n; }
};

int example() {
    counter c;
    wjr::function_ref<int(int) noexcept> add(wjr::nontype<&counter::add>, c);
    wjr::function_ref<const int &() const noexcept> read(wjr::nontype<&counter::value>, &c);
    add(3);
    return read();
}
```

## 契约

- `function_ref(nontype<Fn>, object)` 借用非指针对象左值。临时对象不能直接绑定。
  `function_ref(nontype<Fn>, pointer)` 复制对象指针的值，之后改变指针变量不会改绑。
  两种方式都不接管对象或延长其生命周期。对象必须在每次使用时保持有效且地址稳定。
  对象失效后，所有引用它的副本都不得再调用。
- 调用等价于把绑定对象或对象指针放在调用参数之前，按 `invoke_r` 规则调用常量目标。
  支持成员函数指针、数据成员指针及接受首个参数的普通函数。
  作为目标的函数或成员指针必须非空。调用成员时对象指针必须指向有效对象。
  接受指针的普通函数可以按自己的前置条件处理空指针。
- 签名中的 `const` 施加在被借用的对象上，保留原有的 cv 限定。
  `noexcept` 签名要求调用及返回转换均不抛异常。其他签名按目标行为传播异常。
  绑定本身不抛异常。返回引用时要求调用结果本身为引用且对应指针可隐式转换，
  排除可能产生临时对象的返回转换。调用者仍需保证目标返回的引用有效。
- 构造、复制和分发都是常数额外空间与时间，不分配内存，不生成需要调用者保存的中间闭包。
  目标自身和实参的开销另计。运行时分发可能需要一次间接调用。若静态类型始终可见，
  可以直接调用目标。使用 `all` 基准配置中的 `wjr_function_ref_lambda` 和
  `wjr_function_ref_bound` 比较两种借用方式。

## 标准参照

参考 [C++ 工作草案的 function_ref 构造规则](https://eel.is/c++draft/func.wrap.ref.ctor)。
WJR 沿用已有的 `nontype` 标签和显式函数签名，采用更保守的引用返回约束，
未引入草案的常量包装类型、推导指引或常量求值保证。
