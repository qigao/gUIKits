# gUIkits Interaction

`gUIkits_interaction` 是一个 C++17 头文件目标，唯一的库依赖是
[gUIkits_motion](../motion/README.md)。交互状态由调用方持有。它可以来自窗口、系统返回
回调或测试输入。宿主负责命中测试、方向判定、指针捕获和申请下一帧。应用决定业务动作，
Toad 和 CSS 可以使用进度来控制页面的位移、透明度和遮罩。

## 选择交互

| 入口 | 使用场景 | 如何结束 |
| --- | --- | --- |
| [NavigationStack](include/gUIkits/interaction/navigation.h) | 管理路由栈，用 `previous()` 预览上一页 | `release_back(commit)` 接收决定，`advance` 在弹出页面时只返回一次 true |
| [SwipeProgress](include/gUIkits/interaction/swipe_progress.h) | 已有页面状态，只需要一个归一化进度 | 应用内拖动用 `release`。系统已决定时直接用 `settle`。提交后由应用移除原页面并 `reset()` |
| [ListDrag](include/gUIkits/interaction/list_drag.h) | 可滚动列表区分点按与拖动。用 `begin` 记录行号、纵坐标和滚动位置，`move` 接收最大滚动距离并更新位置 | `release` 仅在同一行点按时返回 true。关闭列表或替换数据时调用 `cancel()` |
| [SwipeReveal](include/gUIkits/interaction/swipe_reveal.h) | 侧滑显示列表操作 | `release(true)` 取消本次拖动，保留拖动前的开合状态 |
| [BottomSheet](include/gUIkits/interaction/bottom_sheet.h) | 只有显示与关闭两种停靠状态的面板 | 用 `needs_frame()` 调度，关闭过程中仍需绘制 |
| [SnapSheet](include/gUIkits/interaction/snap_sheet.h) | 三档高度，内容可以继续滚动 | 拖动把手只改变高度，拖动内容可以越过最高档并滚动 |
| [RefreshScroll](include/gUIkits/interaction/refresh_scroll.h) | 下拉刷新、标题折叠和惯性滚动 | `release` 返回 true 时发出一次刷新请求 |
| [TransformFrame](include/gUIkits/interaction/transform_frame.h) | 画布选框、手柄命中、绕中心旋转与局部缩放 | 从按下时的边向量计算预览，松开时用 `mapping_to` 取得一次变换 |
| [PanZoom](include/gUIkits/interaction/pan_zoom.h) | 图片或地图的平移缩放 | `magnify` 保留手指锚点，`bounds` 返回视口内的内容矩形 |

## 返回手势

一次手势选择一个状态机来决定是否提交。下面分别演示导航栈提交返回，以及系统取消一次
进度已经达到 95% 的侧滑。即便超过应用内阈值也要尊重系统取消。

```cpp
#include <gUIkits/interaction/navigation.h>
#include <gUIkits/interaction/swipe_progress.h>

int main() {
  using namespace gUIkits::interaction;
  NavigationStack<int> routes(1);
  routes.push(2);
  if (!routes.begin_back()) return 1;
  routes.update_back(.75f);
  if (!routes.release_back(true)) return 2;
  int committed = 0;
  for (int i = 0; i < 120; ++i) committed += routes.advance(.016);
  if (committed != 1 || routes.current() != 1) return 3;

  SwipeProgress swipe;
  if (!swipe.begin(0, 1, 0)) return 4;
  swipe.move(.95f, 20);
  swipe.settle(false, {});
  for (int i = 0; i < 120; ++i) if (swipe.advance(16, false)) return 5;
  if (swipe.progress() != 0) return 6;
}
```

示例用循环模拟帧。实际宿主按 `needs_frame()` 或 `settling()` 申请显示帧，每帧推进一次。
**时间单位**　`NavigationStack::advance` 使用秒。其他交互类型的时间戳与帧间隔都使用毫秒。
两种返回状态机的 `advance` 都用返回值通知提交。取消后也要把最后一次采样应用到界面。
启用减少动态效果时传入 `reduced = true`，依然处理返回结果和最后一帧。

## 安装与验证

按[独立安装说明](../motion/README.md#单独安装)导入
`share/slate/gUIkits_interaction/pkg.json`，将 `gUIkits_interaction` 加入目标的 `deps`。
从仓库根目录运行以下命令即可验证全部七种交互，无需窗口或渲染后端。

```sh
slate test --preset windows-llvm-mingw --target test_interaction
```

[行为测试](test_interaction.cpp)覆盖提交、取消、中途接管、边界和静止状态。
旧接口的替换方式见[应用迁移清单](../../docs/APP_MIGRATION.md#已切换的动效接口)。
