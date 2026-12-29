/*
 * gUIkits - LayoutManager
 *
 * 布局计算：CSS 属性同步到 flex 布局系统
 */

#ifndef GUIKITS_LAYOUT_MANAGER_H
#define GUIKITS_LAYOUT_MANAGER_H

#include <gUIkits/export.h>

#include <gUIkits/tree/group.h>
#include <optional>
#include "types.h"

namespace gUIkits {

class GUIKITS_API Element;

/**
 * LayoutManager - 布局管理器
 *
 * 职责：
 * 1. 同步 CSS 属性到 flex 布局属性
 * 2. 计算 auto 尺寸
 * 3. 执行递归布局
 */
class GUIKITS_API LayoutManager {
public:
  // 同步 CSS 属性到 flex 布局（递归）
  static void sync_to_flex(Element* elem, float container_w, float container_h);

  // 执行布局（递归）
  static void perform_layout(Element* elem);

private:
  static void perform_layout_impl(Element* elem, bool assigned_height);
  static void sync_to_flex_impl(
      Element* elem, float container_w, float container_h,
      std::optional<float> used_width = std::nullopt,
      std::optional<float> used_height = std::nullopt);

  // 类型转换（内联实现）
  static gUIkits::layout::PositionMode to_flex_position(Position p) {
    switch (p) {
      case Position::Static:   return gUIkits::layout::PositionMode::Static;
      case Position::Relative: return gUIkits::layout::PositionMode::Relative;
      case Position::Absolute: return gUIkits::layout::PositionMode::Absolute;
      case Position::Fixed:    return gUIkits::layout::PositionMode::Fixed;
      case Position::Sticky:   return gUIkits::layout::PositionMode::Relative;
      default:                 return gUIkits::layout::PositionMode::Static;
    }
  }

  static gUIkits::layout::BoxSizing to_flex_box_sizing(BoxSizing b) {
    switch (b) {
      case BoxSizing::ContentBox: return gUIkits::layout::BoxSizing::ContentBox;
      case BoxSizing::BorderBox:  return gUIkits::layout::BoxSizing::BorderBox;
      default:                    return gUIkits::layout::BoxSizing::ContentBox;
    }
  }
};

} // namespace gUIkits

#endif // GUIKITS_LAYOUT_MANAGER_H
