#include <gUIkits/view_pipeline.h>

#include <stdexcept>

namespace gUIkits {

ViewPipelineResult ViewPipeline::update(ViewPipelineHost& host) {
  return update(host, true);
}

ViewPipelineResult ViewPipeline::update(ViewPipelineHost& host, bool allow_paint) {
  ViewPipelineResult result{};

  if (!host.has_view_root()) {
    set_state(ViewLifecycleState::Idle);
    last_result_ = result;
    return last_result_;
  }

  bool container_queries_reconciled = false;
  for (int pass = 0; pass < 4; ++pass) {
    if (host.needs_style_stage()) {
      set_state(ViewLifecycleState::Styling);
      host.run_style_stage();
      result.styled = true;
      set_state(ViewLifecycleState::Styled);
    }

    if (host.needs_layout_stage()) {
      set_state(ViewLifecycleState::Layout);
      host.run_layout_stage();
      result.laid_out = true;
      set_state(ViewLifecycleState::LaidOut);
    }

    host.run_layout_semantics_stage();

    if (host.needs_style_stage() || host.needs_layout_stage()) {
      continue;
    }

    if (!container_queries_reconciled && host.run_container_query_stage()) {
      container_queries_reconciled = true;
      continue;
    }
    break;
  }

  if (host.needs_style_stage() || host.needs_layout_stage()) {
    throw std::logic_error("ViewPipeline style/layout did not stabilize within four passes");
  }

  host.run_positioning_stage();
  if (host.needs_style_stage() || host.needs_layout_stage()) {
    throw std::logic_error("ViewPipeline positioning invalidated style/layout before render");
  }

  const bool needs_paint = host.needs_render_stage();
  if (!needs_paint || !allow_paint) {
    result.paint_deferred = needs_paint;
    if (state_ != ViewLifecycleState::Styled) {
      set_state(ViewLifecycleState::LaidOut);
    }
    result.state = state_;
    last_result_ = result;
    return last_result_;
  }

  set_state(ViewLifecycleState::Rendering);
  host.run_render_stage();
  result.rendered = true;
  set_state(ViewLifecycleState::Rendered);

  result.state = state_;
  last_result_ = result;
  return last_result_;
}

} // namespace gUIkits
