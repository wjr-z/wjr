# WJR AI Agent 说明

## AI 工作上下文

- 每次进入本仓库的对话，先读取 [Skills 清单](docs/ai/skills.md)，按任务匹配并使用其中已安装的本机技能；同一会话不重复加载。只读取命中技能的 `SKILL.md` 和当前需要的引用，不批量加载全部正文。
- 技能正文保存在本机 `$CODEX_HOME/skills`（未设置时为 `~/.codex/skills`），不复制到仓库。技能缺失时如实说明，禁止声称已经使用；不要在对话启动时自动安装或更新。
- 技能通用建议须服从用户要求和本仓库合同：C++20、Doxygen、专门输入域、零开销目标、最小相关验证及当前并行上限均优先；不因通用任务流额外引入审批、强制全量测量或无限细分任务。
- 本文件是仓库级 AI agent 指令；开始修改前先阅读与任务直接相关的源码、测试和构建配置。
- 保持修改聚焦，优先修复控制行为的最近代码路径；不要因为发现无关问题而扩大范围。
- 尊重工作区中已有的用户修改、暂存内容和未跟踪文件，不使用 `git reset --hard` 或 `git checkout --` 覆盖它们。
- 除非用户明确要求，不创建提交、不创建分支，也不修改生成目录或 vendored third-party 代码。
- `.github/copilot-instructions.md`、`.clang-tidy`、`.clangd`、日志文件和 `third-party/abseil-cpp/` 是本地开发文件，不应提交或发布；这些文件应保持在 `.gitignore` 中。
- `tools/` 下的本地辅助脚本和数据默认不应提交；唯一例外是用户明确保留的 `tools/generate_coverage_report.py`。
- 修改行为时优先补充或更新针对性测试；完成后运行与修改范围最小且最相关的构建、测试或配置校验，并报告未运行的检查。

## 项目

- 这是一个使用 CMake 构建的库，最低 C++20；`WJR_CXX_STANDARD` 支持 20 和 23。大多数架构相关的优化针对 x64。
- 公共头文件位于 `include/wjr`，实现代码位于 `src`。
- 根目录的 `CMakeLists.txt` 是构建选项和 target 依赖关系的权威来源。
- 各模块的用途和 CMake alias 见 [模块说明](docs/modules/README.md)。
- `third-party` 下是 vendored 依赖；除非任务明确针对第三方代码，否则不要修改。

## 接口设计与兼容性

- 全仓库新增和整改均遵循[接口设计与兼容性规范](docs/design/public-api.md)。先区分正式 API、面向使用者的实验接口和实现细节。内部实现优先用局部作用域、私有成员或已有的 `detail` 命名空间，遵守 C++ 保留标识符规则。
- 正式 API 有对应标准组件时，核对适用版本的条文或 WG21 文档，说明扩展和差异。用声明、Doxygen 及必要的模块文档明确类型约束、输入域、寿命、失败行为和成本，并测试关键边界。
- 整改已有功能时核对文档、安装入口和调用点。保留现有公共契约，按模块验证兼容性。内部抽取保持热路径可内联。

## 优化与可移植性

- 这是高度优化的 C++ 库；修改底层数值或内存路径时，先检查现有的 `WJR_HAS_*`、编译器版本、C++ 标准和架构宏，再选择 builtin、intrinsic、SIMD 或 inline assembly。
- 主要支持 GCC、Clang 和 MSVC，以及 Windows/Linux 的 x86/x64；除非有可靠的编译器和目标平台依据，不要假设 ARM 或其他架构具备同样的优化指令。
- 每个 builtin 或 assembly 快速路径都必须有宏守卫，并提供语义等价的 fallback；不能使用 `__has_builtin`、编译器专属函数或汇编作为无条件实现。
- 保持 C++20 兼容性；使用可选或较新标准库设施时按 feature-test macro 分发。涉及整数溢出、移位和指针运算时避免未定义行为，优先复用已有的 traits、`WJR_HAS_*` 分发和 fallback 约定。
- `wjr::config` 提供通用头文件和语言要求；只有显式标记 `ARCH_DEPENDENT` 的数值模块依赖 `wjr::isa`。不要把 `-march=native` 加入所有 target 的通用配置。
- `build`、`build_asan`、`CMakeFiles`、`compile_commands.json` 等是生成内容，不应纳入修改。

## 构建和测试

- 使用 `build` 等源码目录之外的目录进行构建。
- 配置时添加 `-DWJR_BUILD_TESTS=ON`，构建 `tests` target 后使用 `ctest --test-dir build --output-on-failure` 运行测试。
- 覆盖率需要使用 Clang，同时配置 `-DWJR_BUILD_TESTS=ON` 和 `-DWJR_ENABLE_COVERAGE=ON`，然后构建 `coverage` target。
- 配置时添加 `-DWJR_BUILD_BENCHMARKS=ON`，然后构建 `benchmarks` target。
- 复现问题时保留原来的构建类型和相关选项。
- 推荐使用源码目录之外的构建目录，例如 `build`；不要把生成文件写入源码目录。

## CI

- CI workflow 位于 `.github/workflows`；根目录 `CMakeLists.txt` 仍是构建选项和 target 的权威来源。
- 修改 `AGENTS.md`、`.gitignore`、文档或其他不影响构建的本地/流程元数据时，应检查 Linux 和 Windows workflow 的 `paths-ignore` 是否同步；`pre-commit.yml` 仍负责格式规则和 hook 配置相关变更。
- `linux.yml` 在 `ubuntu-24.04` 上测试 Clang 17-20 和 GCC 11-14，默认 C++20，覆盖 C++20/baseline 和 C++23/baseline，启用测试和 ASan，并运行 GMP 测试环境。
- Linux、coverage、pre-commit 和 benchmark workflow 固定使用 `ubuntu-24.04`；升级 runner 版本前先验证工具链、依赖和系统库。Linux 编译缓存由现成 ccache action 管理，普通编译共享缓存，仅真实 native 编译通过 launcher 附加 CPU 指纹；不要移除这层区分或将 native 简化为常量缓存标记。
- `windows.yml` 在 `windows-latest` 上测试 MSVC 和 Clang，安装 NASM，关闭 GMP 测试，并运行 Windows 测试。
- Windows 两项通过固定版本的官方 sccache action 缓存 C/C++ 编译（包括测试对象），不缓存 CMake build 目录；Clang 的 native 身份仅附加到实际带 native 参数的编译，MSVC 保持 baseline。缓存命中仍可能打印 Ninja 的 Building 行，应看 backend statistics；详见 [CI 缓存说明](docs/performance/ci-cache.md)。
- Windows CI 保持 MSVC 和 Clang 两项；新的标准版本、ISA 和安装组合优先放在 Linux 验证，不自行增加 Windows 矩阵或额外耗时步骤。
- Linux、Windows 和 pre-commit workflow 都在 `main` 的 push、pull request 上运行，也支持手动 `workflow_dispatch`；Linux/Windows workflow 会跳过仅修改 `README.md`、`docs/**`、`AGENTS.md`、`.gitignore`、`.editorconfig`、`.gitattributes`、`.clang-format`、`.pre-commit-config.yaml` 或 pre-commit workflow 的变更。
- coverage workflow 仅在每周一 04:43 UTC 或手动 `workflow_dispatch` 时运行，不在 push/PR 上运行；与每周一 03:17 UTC 的 benchmark 错开。只有 `main` 上的定时或手动运行发布 GitHub Pages，其他分支的手动运行仅上传报告 artifact；coverage 不使用文件路径排除规则。
- pre-commit workflow 不使用这些排除项，格式规则或 hook 配置变化应由它负责验证；源码、测试、依赖、LSan 配置以及 Linux/Windows workflow 的变化仍应触发对应编译 CI。
- 修改编译器选项、依赖、测试配置或 workflow 时，至少运行对应平台或 target 的最小验证；不要把 GitHub Actions 生成目录或缓存提交到仓库。

## Target

- `wjr` 是最终库 target，同时提供 `wjr::wjr` alias。
- 模块 alias 使用 `wjr::<module>` 的形式，对应的实现 target 名称为 `wjr-<module>`。
- 其他 CMake 项目应优先链接 `wjr::` alias，不要依赖实现 target 的名称。

## 修改规则

- 保持修改聚焦，并遵循附近 CMake 和 C++ 代码的风格。
- 除非任务明确要求，不要修改 `build`、`build_asan`、`CMakeFiles`、`compile_commands.json` 等生成文件或构建目录。
- 除非任务明确针对第三方代码，不要修改 `third-party` 下的 vendored 代码。
- 除非任务明确要求破坏性变更，否则保持公共 API 和 C++20 兼容性。
- 对行为变更添加或更新针对性的测试。
- 完成前运行与修改最相关的、范围最小的构建或测试 target，并报告缺失的依赖或失败的检查。

## 格式化与换行

- `.editorconfig` 和 `.gitattributes` 统一文本文件使用 LF；新增或修改文件应保留 LF 和末尾换行。
- 不要用会自动补充末尾换行的批处理工具覆盖没有末尾换行的旧文件，除非任务明确要求修复该问题。
- 需要批量归一化已跟踪文件时，使用 `git add --renormalize -u`；它不会添加未跟踪文件，但会暂存已跟踪文件的当前修改，执行后必须检查 `git diff --cached`。
- 不要使用 `git add .` 代替上述命令，因为工作区可能包含日志、构建产物或用户自己的未跟踪文件。

## Pre-commit

- 代码格式检查由根目录 `.pre-commit-config.yaml` 管理，使用 `pre-commit/mirrors-clang-format` 的 `v18.1.8`，不依赖开发者本机预装的 clang-format。
- hook 检查 C/C++ 文件，排除 `third-party`、`build`/`build_*` 目录及 demo 中上游 simdjson 的合并文件；不要另行创建仓库内自定义 hook 或安装脚本。
- 修改或新增 C/C++ 文件后，提交前必须运行 `python -m pre_commit run clang-format --all-files`，确保代码符合根目录 `.clang-format`；不要只运行编译和测试。
- pre-commit 没有数值型并行度配置，`require_serial` 只能将单个 hook 限制为串行；默认配置不强制串行，以免本地检查变慢。
- 本地标准流程：
	- `python -m pip install pre-commit`
	- `python -m pre_commit install`
	- `python -m pre_commit run --all-files`
- `.github/workflows/pre-commit.yml` 在 `main` 的 push 和 pull request 上只检查变更文件，手动 `workflow_dispatch` 执行全量检查；修改格式规则时要同时考虑本地 hook 和 GitHub Actions。