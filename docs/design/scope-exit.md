# 作用域退出与构造回滚

单独包含 `<wjr/scope_exit.hpp>` 即可使用。守卫在正常返回、提前返回和异常展开时都会执行清理。
成功提交后调用 `release()` 取消清理，可以重复调用。移动构造转移清理责任，已经取消的守卫移动后仍然无效。

## 按值保存清理动作

```cpp
bool update(int &value, int next) {
    wjr::scope_exit rollback([&value, old = value]() noexcept { value = old; });
    value = next;
    if (value < 0)
        return false;
    rollback.release();
    return true;
}
```

`scope_exit` 按值保存动作，析构时将其作为左值调用。安装、调用和销毁动作都必须保证不抛异常。
只有动作能无异常移动构造时才能移动守卫。守卫自身不分配内存，捕获对象的构造成本由调用方决定。
函数指针必须有效，借用对象要活到清理结束。

## 对一个对象执行固定动作

```cpp
inline void clear_size(unsigned &size) noexcept { size = 0; }

void initialize(unsigned &size, void (*construct)()) {
    wjr::scope_exit_for<unsigned, clear_size> rollback(size);
    construct();
    rollback.release();
}
```

`scope_exit_for<T, Action>` 借用左值，要求 `Action(target)` 有效且不抛异常。
动作在编译期确定，唯一的数据成员是目标指针。空指针表示已取消或已转移。
这种表示适合已有单一回滚目标的底层代码，避免再存储独立的激活标记。

`basic_vector` 的填充、拷贝和已知长度的区间构造共用一处存储初始化逻辑。
未初始化算法负责销毁失败前已构造的元素，守卫仅将逻辑长度归零，委托构造后的析构函数负责释放存储。
详见[容器构造失败时的对象寿命](construction-lifetime.md)。
