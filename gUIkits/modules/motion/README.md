# gUIkits Motion

`gUIkits_motion` 是独立的 C++17 静态库。它只使用标准库，输入时间、进度、几何或数值参数，
返回采样结果。它不创建窗口、访问元素树、解释 CSS、执行脚本或调度系统帧。
使用自绘画布、图表或离线时间轴时，可以单独链接这个目标。

## 选择模块

| 任务 | 目标与入口 |
| --- | --- |
| 过渡、关键帧、循环、暂停、变速、分步编排 | `gUIkits_motion` 的 [timeline.h](include/gUIkits/motion/timeline.h) 和 [easing.h](include/gUIkits/motion/easing.h) |
| 弹簧、速度和惯性 | [spring.h](include/gUIkits/motion/spring.h)、[drag_velocity.h](include/gUIkits/motion/drag_velocity.h)、[fling.h](include/gUIkits/motion/fling.h) |
| 时间戳处理、矩形插值 | [frame_clock.h](include/gUIkits/motion/frame_clock.h)、[layout.h](include/gUIkits/motion/layout.h) |
| 卡片堆叠、通知分批进入和到期 | [stack.h](include/gUIkits/motion/stack.h) 中的 `stack_placement` 和 `NotificationSequence` |
| 导航栈、滑动、面板、刷新、缩放 | [gUIkits_interaction](../interaction/README.md)，只依赖 Motion。命名空间为 `gUIkits::interaction` |
| 从元素采样、读取样式参数、滚动视口或设置减少动态效果 | UI 库的 [core/presentation.h](../../include/gUIkits/core/presentation.h)。XML 与 Toad 示例见[动效设计](../../docs/MOTION_DESIGN.md) |

## 在桌面控件中复用

[桌面控件](../../docs/MOTION_DESIGN.md#桌面控件的交互过渡)通过
`transition: motion-progress 120ms ease-out` 定义交互过渡。
树的展开标记、菜单、工具栏、Tab、弹窗和列表重排都可以共用 Box 的时钟和减少动态效果设置。

[gChart 示例](../../docs/MOTION_DESIGN.md#让-gchart-和说明文字同步播放)演示了如何让
Toad 触发一次播放，让图表和文字共享 Motion 时间轴。自绘控件可以在绘制和命中测试时
读取同一个 `motion-progress`。暂停、定位、倍速和减少动态效果由现有的播放组和样式系统处理。

## 独立使用

以下示例在第 250 毫秒采样一条 500 毫秒的线性轨道。物理量由调用方定义。

```cpp
#include <gUIkits/motion/timeline.h>

int main() {
  using namespace gUIkits;
  motion::Animation track;
  track.duration_ms = 500;
  track.easing_fn = easing::linear;
  const std::vector<motion::Keyframe<float>> points{{0, 20}, {1, 80}};
  auto position = track.progress(250);
  if (!position) return 1;
  float x = motion::sample_keyframes(points, *position,
      [](float a, float b, float t) { return a + (b - a) * t; });
  return x == 50 ? 0 : 1;
}
```

* 按偏移升序提供关键帧。调用方负责校验数值、单位以及自定义值的插值规则。
  `Animation::progress` 返回空值时使用底层值。持有末帧的轨道仍可采样，静止时无需请求连续帧。
* 共享时钟用 `std::make_shared<motion::Timeline>(now_ms)` 创建。同组轨道共享该指针。
  调用 `control(now_ms, paused, rate, seek_ms)` 改变时钟。省略定位参数时从当前进度继续。
* 过渡使用 `Transition::easing_type` 选择曲线。选择 `CubicBezier` 时给 `bezier` 提供两个控制点的坐标。
* 编排时将有限轨道加入一个新的 `StepSchedule`。调用 `compose()` 得到总时长，
  把 `start(track.step)` 赋给对应轨道的 `start_time_ms`。同一步的轨道并行，后一步等待最长的有限轨道。
  无限轨道不延长组时长。追加轨道后可再次调用 `compose()`，删除轨道时重新建表。
* 对于手势或滚动驱动的组，用 `Timeline(now_ms, true)` 和 `drive(progress, span_ms)`。
  进度限制在 0 到 1，传入 `std::nullopt` 清除采样。驱动源、捕获、取消及焦点由使用方管理。
* `FrameClock::tick` 接收秒并返回毫秒。时间轴和惯性使用毫秒，`Spring::advance` 的时间步长为秒。
  弹簧频率使用弧度每秒。不要把同一次显示帧的间隔重复传入同一物理状态。

## 验证

从仓库根目录运行 Slate 测试。只选择 `test_motion` 时无需编译交互测试和 UI 库。

```sh
slate test --preset windows-llvm-mingw --target test_motion --target test_interaction
```

也可以只复制本目录，用任一 C++17 工具链运行相同的测试。以下命令从本目录执行。

```sh
c++ -std=c++17 -Iinclude timeline.cpp spring.cpp test_motion.cpp -o test_motion
./test_motion
```

独立测试覆盖时间轴、插值和物理结果。核心适配另由 `test_typed_transition`、
`test_typed_animation`、`test_event_dispatcher` 与 `test_toad_application` 检查。
应用回归和已移除的入口见[迁移清单](../../docs/APP_MIGRATION.md)。

## 单独安装

以下命令从仓库根目录安装 Windows x64 的开发文件。使用 Android 工具链时把预设改为
`android-ndk-arm64`，并给该平台指定不同的安装目录。只使用 Motion 时可省略交互目标。

```sh
slate install --preset windows-llvm-mingw --target gUIkits_motion --target gUIkits_interaction --components dev --prefix build/motion-sdk
```

保留 `include`、`lib` 和 `share` 的相对位置。在消费项目的 `libraries` 中导入所需的
`share/slate/gUIkits_motion/pkg.json` 或 `share/slate/gUIkits_interaction/pkg.json`。
将同名目标加入使用方的 `deps`。交互包会传递静态库。其他构建系统可以读取
`lib/pkgconfig`，也可以直接使用安装包内的头文件和 `lib/libgUIkits_motion.a`。
应用需提供与目标平台匹配的 C++ 运行库。
