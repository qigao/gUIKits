#include "gallery.h"

#include <gUIkits/computed_style.h>
#include <gUIkits/render_command.h>
#include <gUIkits/components/calendar_widget.h>
#include <gUIkits/components/checkbox_widget.h>
#include <gUIkits/components/dropdown_widget.h>
#include <gUIkits/components/input_widget.h>
#include <gUIkits/components/radio_widget.h>
#include <gUIkits/components/select_widget.h>
#include <gUIkits/components/slider_widget.h>
#include <gUIkits/components/spinner_widget.h>
#include <gUIkits/components/switch_widget.h>
#include <gUIkits/components/table_widget.h>
#include <gUIkits/components/toast_widget.h>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {

using namespace gUIkits;
using shadcn_gallery::check;

void require(bool condition, const std::string &message) {
  if (!condition) throw std::runtime_error(message);
}

std::vector<std::string> rendered_versions(Element &host) {
  RenderCommandList commands(gUIkits::graphics::RendererCapabilities{});
  host.widget_as<TableWidget>()->emit_render_commands(host, commands);
  std::vector<std::string> versions;
  for (const auto &command : commands.commands()) {
    const auto *text = std::get_if<DrawTextCommand>(&command);
    if (text && !text->text.empty() && text->text.front() >= '0' && text->text.front() <= '9') {
      versions.push_back(text->text);
    }
  }
  return versions;
}

void verify(GCanvasWindowHost &host, bool compact) {
  auto &app = host.application();
  auto &box = app.box();
  const auto element = [&](const char *id) -> Element & {
    auto *found = box.get_by_id(id);
    require(found != nullptr, std::string("Missing ") + id);
    return *found;
  };
  const auto send = [&](Event event) {
    const auto result = app.dispatch_event(event);
    require(static_cast<bool>(result), result.error.message);
  };
  const auto key = [&](KeyCode code, int mods = 0) {
    send(Event::key_down(code, mods));
    send(Event::key_up(code, mods));
  };
  const auto activate = [&](const char *id, KeyCode code = KeyCode::Enter) {
    box.set_focus(&element(id));
    key(code);
    check(host.pump_once(0));
  };
  const auto click = [&](Element &target) {
    const float x = target.absolute_x() + target.width() / 2;
    const float y = target.absolute_y() + target.height() / 2;
    send(Event::mouse_down(x, y));
    send(Event::mouse_up(x, y));
    check(host.pump_once(0));
  };

  check(host.pump_once(0));
  auto &root = element("shadcn-gallery");
  require(element("foundations").has_layout() && element("primary-button").width() > 40,
          "Foundations did not render");
  const auto light = root.computed_style().background_color;
  require(light.r > 0.95f &&
          element("primary-button").computed_style().background_color.r < 0.3f,
          "Light theme tokens did not reach the native button");
  require(element("outline-button").computed_style().background_color.r > 0.95f &&
          element("clear-button").computed_style().background_color.r > 0.65f &&
          element("ghost-button").computed_style().background_color.a == 0,
          "The shadcn button variants did not reach native rendering");
  activate("primary-button");
  require(element("button-status").text() == "Example completed.", "Button did not run its Toad action");
  require(element("overview-panel").is_visible() && !element("activity-panel").is_visible(),
          "The tabs did not show the initial panel");
  activate("release-tabs", KeyCode::Right);
  require(!element("overview-panel").is_visible() && element("activity-panel").is_visible(),
          "Right Arrow did not select the next tab panel");
  activate("theme-toggle");
  require(root.computed_style().background_color.r < 0.2f && element("theme-toggle").text() == "Light" &&
          element("primary-button").computed_style().background_color.r > 0.85f,
          "Dark theme did not recolor the gallery and native button");

  auto &release_table = element("release-table");
  auto &release_count = element("release-count");
  auto &release_page = element("release-page");
  auto &release_filter = element("release-filter");
  auto &release_order = element("release-order");
  auto &release_empty = element("release-empty");
  auto &release_pages = element("release-pagination");
  auto &release_previous = element("previous-release-page");
  auto &release_next = element("next-release-page");
  require(release_table.width() >= 245 && release_count.text() == "7 releases" &&
          release_page.text() == "Page 1 of 3" && release_previous.has_state("disabled"),
          "The table did not start with three pages or its columns did not fit");
  require(release_order.absolute_y() >= release_filter.absolute_y() + release_filter.height() ||
          release_order.absolute_x() >= release_filter.absolute_x() + release_filter.width(),
          "The filter and sort controls overlap");
  require(release_table.absolute_y() - release_order.absolute_y() - release_order.height() <= 18 &&
          release_page.height() <= release_next.height(), "The release controls occupy extra vertical space");
  require(rendered_versions(release_table) == std::vector<std::string>{"2.4.0", "2.3.1", "2.3.0"},
          "The first page did not render the newest releases");
  activate("next-release-page");
  require(release_page.text() == "Page 2 of 3" &&
          rendered_versions(release_table) == std::vector<std::string>{"2.2.2", "2.2.1", "2.2.0"},
          "Enter did not move to the next page of releases");
  click(release_next);
  require(release_page.text() == "Page 3 of 3" && release_next.has_state("disabled") &&
          rendered_versions(release_table) == std::vector<std::string>{"2.1.4"},
          "The final page did not render the remaining release and disable Next");
  click(release_next);
  require(release_page.text() == "Page 3 of 3", "Clicking a disabled Next changed the page");
  activate("previous-release-page", KeyCode::Space);
  require(release_page.text() == "Page 2 of 3", "Space did not return to the previous page");
  activate("release-order", KeyCode::Down);
  require(release_page.text() == "Page 1 of 3" &&
          rendered_versions(release_table) == std::vector<std::string>{"2.1.4", "2.2.0", "2.2.1"},
          "Changing the release order did not sort the rows and reset pagination");

  activate("next-release-page");
  box.set_focus(&release_filter);
  send(Event::text_input("PUBLISHED"));
  check(host.pump_once(0));
  require(release_count.text() == "2 releases" && release_page.text() == "Page 1 of 1" &&
          release_next.has_state("disabled") &&
          rendered_versions(release_table) == std::vector<std::string>{"2.2.2", "2.3.1"},
          "Filtering did not keep the sort order or reset the current page");
  key(KeyCode::A, static_cast<int>(KeyMod::Control));
  send(Event::text_input("unmatched"));
  check(host.pump_once(0));
  require(release_empty.is_visible() && release_count.text() == "0 releases" &&
          !release_table.is_visible() && !release_pages.is_visible(), "No matches did not show the empty state");
  key(KeyCode::Tab);
  key(KeyCode::Tab);
  require(box.focused_element() == &element("clear-release-filter"), "Tab did not reach Clear filter");
  key(KeyCode::Enter);
  check(host.pump_once(0));
  require(box.focused_element() == &release_filter && release_table.is_visible() &&
          !release_empty.is_visible() && release_count.text() == "7 releases" &&
          release_page.text() == "Page 1 of 3", "Clear filter did not restore the table and focus");

  auto &scroll = element("gallery-scroll");
  auto &foundations_button = element("show-foundations");
  auto &forms_button = element("show-forms");
  auto &overlays_button = element("show-overlays");
  const float nav_y = forms_button.absolute_y();
  require(foundations_button.absolute_y() == nav_y && overlays_button.absolute_y() == nav_y &&
          overlays_button.absolute_x() + overlays_button.width() <= root.width(),
          "Category buttons do not fit on one row");
  require(scroll.absolute_y() - (nav_y + forms_button.height()) <= 16,
          "The category bar takes more than one row of space");
  send(Event::mouse_wheel(scroll.absolute_x() + 5, scroll.absolute_y() + scroll.height() / 2, 0, -4));
  check(host.pump_once(0));
  const float scrolled = scroll.scroll_y();
  require(!compact || scrolled > 0, "Mouse wheel did not scroll the compact examples");
  require(forms_button.absolute_y() == nav_y, "Category navigation moved when the examples scrolled");
  click(foundations_button);
  require(box.focused_element() == &foundations_button && scroll.scroll_y() == scrolled,
          "Clicking the current category changed the scroll position");
  key(KeyCode::Tab);
  require(box.focused_element() == &forms_button, "Tab did not move to the next category");
  key(KeyCode::Space);
  check(host.pump_once(0));
  require(forms_button.attribute("aria-current") && *forms_button.attribute("aria-current") == "page",
          "Space did not select Forms");
  require(element("forms").has_layout() && !element("foundations").is_visible(),
          "Switching to Forms did not show the right examples");
  require(scroll.scroll_y() == 0, "Switching to Forms did not reset scrolling");
  auto &project = element("project");
  auto &activity = element("activity");
  if (compact)
    require(activity.absolute_y() > project.absolute_y() && activity.absolute_x() > 0 &&
            activity.absolute_x() + activity.width() <= root.width() + 1, "Forms do not stack in the compact layout");
  if (!compact)
    require(activity.absolute_x() > project.absolute_x() + project.width() - 1, "Forms are not side by side");
  key(KeyCode::Tab);
  key(KeyCode::Tab);
  require(box.focused_element() == &scroll, "The examples cannot be reached from the category buttons");
  if (compact) {
    key(KeyCode::PageDown);
    check(host.pump_once(0));
    require(scroll.scroll_y() > 0 && overlays_button.absolute_y() == nav_y,
            "Page Down did not scroll the examples independently of the navigation");
    key(KeyCode::Home);
    check(host.pump_once(0));
    require(scroll.scroll_y() == 0, "Home did not return to the first example");
  }
  key(KeyCode::Tab);
  require(box.focused_element() == &project, "Tab did not enter the active category's first control");
  key(KeyCode::End);
  send(Event::text_input(" lab"));
  check(host.pump_once(0));
  require(element("project-preview").text() == "Release workspace lab", "Text entry did not update the preview");
  activate("channel", KeyCode::Down);
  require(element("channel").widget_as<SelectWidget>()->selected_value() == "Stable", "Select did not change");
  const auto part_color = [&](const char *selector, const char *token) {
    const auto *part = box.query_selector(selector);
    require(part, std::string("Missing control part ") + selector);
    const auto expected = root.computed_style().get_variable_color(token, Color{});
    const auto actual = part->computed_style().background_color;
    return actual.a > 0.99f && std::abs(expected.r - actual.r) < 0.005f &&
           std::abs(expected.g - actual.g) < 0.005f && std::abs(expected.b - actual.b) < 0.005f;
  };
  require(part_color("#activity > box", "--primary") && part_color("#reminders > track", "--input") &&
          part_color("#daily > circle", "--primary") && part_color("#daily > dot", "--primary-foreground"),
          "Initial form parts did not use the active shadcn palette");
  activate("activity", KeyCode::Space);
  activate("reminders", KeyCode::Space);
  activate("weekly", KeyCode::Space);
  require(!activity.widget_as<CheckboxWidget>()->is_checked(), "Checkbox did not toggle");
  require(element("reminders").widget_as<SwitchWidget>()->is_checked(), "Switch did not toggle");
  require(element("weekly").widget_as<RadioWidget>()->is_checked() &&
          !element("daily").widget_as<RadioWidget>()->is_checked(), "Radio selection was not exclusive");
  require(part_color("#activity > box", "--background") && part_color("#reminders > track", "--primary") &&
          part_color("#daily > circle", "--background") && part_color("#weekly > circle", "--primary"),
          "Form parts did not repaint after keyboard selection");
  activate("volume", KeyCode::Right);
  require(element("volume").widget_as<SliderWidget>()->value() == 50, "Slider did not advance by one step");

  auto &date_field = element("schedule-date");
  auto &date_input = *date_field.widget_as<InputWidget>();
  auto &date_trigger = element("open-schedule-calendar");
  auto &date_calendar = element("schedule-calendar");
  auto &picker_calendar = *date_calendar.widget_as<CalendarWidget>();
  auto &date_error = element("schedule-date-error");
  auto &date_status = element("schedule-date-status");
  require(date_trigger.absolute_x() >= date_field.absolute_x() + date_field.width() &&
          date_trigger.absolute_x() + date_trigger.width() <= root.width(), "Date input group overlaps or overflows");
  activate("save-schedule-date");
  const auto *invalid = date_field.attribute("aria-invalid");
  require(date_error.is_visible() && box.focused_element() == &date_field &&
          invalid && *invalid == "true", "Submitting an empty date did not show an associated field error");
  send(Event::text_input("2027-02-29"));
  key(KeyCode::Enter);
  check(host.pump_once(0));
  require(date_error.is_visible() && date_status.text() == "No release date scheduled.",
          "The date field accepted February 29 in a non-leap year");
  key(KeyCode::A, static_cast<int>(KeyMod::Control));
  send(Event::text_input("2028-02-28"));
  key(KeyCode::Enter);
  check(host.pump_once(0));
  require(!date_error.is_visible() && date_status.text() == "Release scheduled for 2028-02-28.",
          "Submitting a valid typed date did not update the release schedule");

  key(KeyCode::Tab);
  require(box.focused_element() == &date_trigger, "Tab did not reach the calendar button");
  key(KeyCode::Enter);
  check(host.pump_once(0));
  require(date_calendar.is_visible() && picker_calendar.selected_date() == Date{2028, 2, 28},
          "The date picker did not open on the typed date");
  key(KeyCode::Tab);
  require(box.focused_element() == &date_calendar, "Tab did not reach the date picker calendar");
  key(KeyCode::Right);
  require(picker_calendar.selected_date() == Date{2028, 2, 29}, "Right Arrow skipped leap day");
  key(KeyCode::Right);
  require(picker_calendar.view_date() == Date{2028, 3, 1}, "Calendar navigation did not cross the month boundary");
  key(KeyCode::Left);
  key(KeyCode::Space);
  check(host.pump_once(0));
  require(!date_calendar.is_visible() && date_input.text() == "2028-02-29" && box.focused_element() == &date_trigger,
          "Choosing a date with the keyboard did not populate the field and return focus");
  key(KeyCode::Tab);
  require(box.focused_element() == &element("save-schedule-date"), "Tab did not reach Set date after choosing a date");
  key(KeyCode::Enter);
  check(host.pump_once(0));
  require(date_status.text() == "Release scheduled for 2028-02-29.", "The schedule did not accept a valid leap day");

  box.set_focus(&date_trigger);
  check(host.pump_once(0));
  click(date_trigger);
  require(date_calendar.is_visible(), "Clicking Calendar did not reopen the date picker");
  key(KeyCode::Tab);
  check(host.pump_once(0));
  click(date_calendar);
  require(!date_calendar.is_visible() && date_input.text() == "2028-02-09",
          "Clicking a day did not populate the release date");
  activate("open-schedule-calendar");
  key(KeyCode::Tab);
  check(host.pump_once(0));
  const float next_month_x = date_calendar.absolute_x() + date_calendar.width() - 20;
  const float next_month_y = date_calendar.absolute_y() + 24;
  send(Event::mouse_down(next_month_x, next_month_y));
  send(Event::mouse_up(next_month_x, next_month_y));
  key(KeyCode::Down);
  require(picker_calendar.selected_date() == Date{2028, 3, 8},
          "The keyboard did not move by a week in the month opened with the pointer");
  key(KeyCode::Escape);
  check(host.pump_once(0));
  require(!date_calendar.is_visible() && date_input.text() == "2028-02-09" &&
          box.focused_element() == &date_trigger, "Escape did not dismiss the date picker while preserving the date");

  auto &calendar = element("release-calendar");
  box.set_focus(&calendar);
  check(host.pump_once(0));
  click(calendar);
  require(calendar.widget_as<CalendarWidget>()->selected_date() == Date{2024, 1, 10},
          "Clicking the center day of the January calendar did not select it");

  auto &format_bold = element("format-bold");
  auto &format_caps = element("format-caps");
  auto &format_preview = element("format-preview");
  key(KeyCode::Tab);
  require(box.focused_element() == &format_bold, "Tab did not enter the toggle group");
  key(KeyCode::Space);
  key(KeyCode::Right);
  require(box.focused_element() == &format_caps && format_bold.tab_index == -1 && format_caps.tab_index == 0,
          "Right Arrow did not move the toggle group's tab stop");
  key(KeyCode::Enter);
  check(host.pump_once(0));
  require(format_preview.has_class("is-bold") && format_preview.has_class("is-uppercase"),
          "The toggle group did not apply both formats");
  key(KeyCode::Left);
  key(KeyCode::Space);
  click(element("format-underline"));
  require(!format_preview.has_class("is-bold") && format_preview.has_class("is-uppercase") &&
          format_preview.has_class("is-underlined"), "Keyboard and pointer toggles did not update the preview independently");

  auto &verification = element("verification-example");
  auto &code_host = element("preview-code");
  auto &code = *code_host.widget_as<InputWidget>();
  auto &verify_button = element("verify-preview-code");
  auto &verification_status = element("verification-status");
  auto &spinner_host = element("verification-spinner");
  auto &spinner = *spinner_host.widget_as<SpinnerWidget>();
  const auto finish_verification = [&] {
    for (int frame = 0; frame < 8 && spinner.is_spinning(); ++frame) check(host.pump_once(0.25));
    require(!spinner.is_spinning() && !spinner_host.is_visible() && !code.is_readonly() &&
            !verify_button.has_state("disabled"), "Verification did not end and re-enable the controls");
  };
  require(code_host.width() >= 230 && code_host.absolute_x() + code_host.width() <=
          verification.absolute_x() + verification.width() && !spinner_host.is_visible(),
          "The six code slots do not fit inside the verification card or the idle spinner is visible");
  key(KeyCode::Tab);
  require(box.focused_element() == &code_host, "The code field did not follow the formatting controls in tab order");
  key(KeyCode::Enter);
  require(code_host.attribute("aria-invalid") && verification_status.text() == "Enter all six digits." &&
          !spinner.is_spinning(), "An incomplete verification code did not show a field error");
  send(Event::text_input("2x4-6\n8 1 z 9 7"));
  require(code.text() == "246819" && !code_host.attribute("aria-invalid"),
          "The verification field did not keep the first six digits or clear the incomplete error");
  key(KeyCode::Backspace);
  require(code.text() == "24681", "Backspace did not remove the last code digit");
  send(Event::text_input("9"));
  key(KeyCode::Enter);
  check(host.pump_once(0));
  require(spinner_host.is_visible() && spinner.is_spinning() && code.is_readonly() &&
          verify_button.has_state("disabled") && verification_status.text() == "Checking the sample code…",
          "Submitting a complete code did not show the spinner and guard the pending verification");
  key(KeyCode::Backspace);
  require(code.text() == "246819", "The code changed while verification was pending");
  finish_verification();
  require(code_host.attribute("aria-invalid") && verification_status.text() == "Code did not match. Try 246810." &&
          box.focused_element() == &code_host && code.selected_text() == "246819",
          "An incorrect code did not show a retry message and select the previous entry");
  send(Event::text_input("246-810"));
  box.set_focus(&verify_button);
  check(host.pump_once(0));
  click(verify_button);
  require(spinner.is_spinning(), "Clicking Verify code did not start verification");
  finish_verification();
  require(!code_host.attribute("aria-invalid") && verification_status.text() == "Sample code verified.",
          "The sample code did not reach the verified state");

  auto &checklist = element("release-checklist");
  auto &platform = element("checklist-platform");
  auto &platform_input = *platform.widget_as<InputWidget>();
  auto &platform_toggle = element("checklist-platform-toggle");
  auto &platform_popup = element("checklist-platform-popup");
  auto &platform_error = element("checklist-platform-error");
  auto &checklist_progress = element("checklist-progress");
  auto &checklist_previous = element("checklist-previous");
  auto &checklist_next = element("checklist-next");
  auto &install_check = element("checklist-install");
  auto &launch_check = element("checklist-launch");
  auto &note = element("checklist-note");
  auto &summary = element("checklist-complete");
  require(checklist_progress.text() == "Question 1 of 3" && checklist_previous.has_state("disabled") &&
          platform.absolute_x() < platform_toggle.absolute_x() && !platform_popup.is_visible() &&
          platform.attribute("role") && *platform.attribute("role") == "combobox", "The checklist did not start with a closed LTR combobox");
  activate("checklist-next");
  require(platform_error.is_visible() && platform.attribute("aria-invalid") && box.focused_element() == &platform,
          "The questionnaire moved on without a required platform selection");
  send(Event::text_input("unknown"));
  check(host.pump_once(0));
  require(platform_popup.is_visible() && element("checklist-platform-empty").is_visible() && !platform_error.is_visible(),
          "An unmatched query did not show the combobox empty state and clear validation");
  key(KeyCode::Escape);
  check(host.pump_once(0));
  require(!platform_popup.is_visible() && platform_input.text() == "unknown" && box.focused_element() == &platform,
          "Escape did not close the combobox without changing its query");
  key(KeyCode::A, static_cast<int>(KeyMod::Control));
  send(Event::text_input("Linux"));
  key(KeyCode::Enter);
  check(host.pump_once(0));
  require(platform_input.text() == "Linux x64" && !platform_popup.is_visible(),
          "Enter did not accept the only matching platform");
  key(KeyCode::A, static_cast<int>(KeyMod::Control));
  send(Event::text_input("WINDOWS"));
  key(KeyCode::Down);
  key(KeyCode::Down);
  check(host.pump_once(0));
  require(platform_popup.is_visible() && !element("platform-linux").is_visible() &&
          element("platform-windows-arm").is_visible() && box.focused_element() == &platform &&
          platform.attribute("aria-activedescendant") && *platform.attribute("aria-activedescendant") == "platform-windows-arm",
          "The combobox did not filter options or reflect the highlighted platform while keeping input focus");
  key(KeyCode::Enter);
  check(host.pump_once(0));
  require(platform_input.text() == "Windows Arm64" && !platform_popup.is_visible() &&
          !platform.attribute("aria-activedescendant"), "Enter did not commit the highlighted platform");

  activate("checklist-direction", KeyCode::Down);
  require(checklist.attribute("dir") && *checklist.attribute("dir") == "rtl" &&
          checklist.computed_style().direction == Direction::Rtl && platform.absolute_x() > platform_toggle.absolute_x(),
          "Changing the native select did not reverse the checklist's direction or control placement");
  activate("checklist-next");
  require(checklist_progress.text() == "Question 2 of 3" && box.focused_element() == &element("checklist-checks-heading"),
          "Next did not move the questionnaire to its checks question");
  const auto &rtl_check = *install_check.widget_as<CheckboxWidget>();
  require(rtl_check.box_element()->absolute_x() >= rtl_check.label_element()->absolute_x() + rtl_check.label_element()->width() &&
          checklist_next.absolute_x() >= checklist.absolute_x() &&
          checklist_next.absolute_x() + checklist_next.width() <= checklist_previous.absolute_x(),
          "RTL did not place the checkbox indicator and navigation buttons on their expected sides inside the checklist");
  activate("checklist-next");
  require(element("checklist-checks-error").is_visible(), "An empty checks question did not offer validation or skip");
  activate("checklist-install", KeyCode::Space);
  activate("checklist-launch", KeyCode::Space);
  activate("checklist-next");
  require(checklist_progress.text() == "Question 3 of 3" && note.is_visible(), "Selected checks did not advance to the note question");
  box.set_focus(&note);
  send(Event::text_input("Installer opened on the first try."));
  activate("checklist-previous");
  require(install_check.widget_as<CheckboxWidget>()->is_checked() && launch_check.widget_as<CheckboxWidget>()->is_checked(),
          "Previous did not preserve both selected checks");
  activate("checklist-next");
  activate("checklist-next");
  require(summary.is_visible() && box.focused_element() == &element("checklist-complete-heading") &&
          element("checklist-summary-platform").text() == "Platform: Windows Arm64" &&
          element("checklist-summary-checks").text() == "Checks passed: Clean install, First launch" &&
          element("checklist-summary-note").text() == "Installer opened on the first try.",
          "The questionnaire summary did not include the saved platform, checks, and note");

  activate("checklist-edit");
  activate("checklist-platform-toggle");
  box.set_focus(&element("checklist-direction"));
  check(host.pump_once(0));
  require(!platform_popup.is_visible(), "Moving focus out of the combobox did not dismiss its popup");
  activate("checklist-platform-toggle");
  click(element("platform-linux"));
  require(platform_input.text() == "Linux x64" && !platform_popup.is_visible() && box.focused_element() == &platform,
          "Clicking a platform in the open RTL combobox did not commit it and restore focus");
  activate("checklist-next");
  activate("checklist-skip");
  activate("checklist-next");
  require(summary.is_visible() && element("checklist-summary-platform").text() == "Platform: Linux x64" &&
          element("checklist-summary-checks").text() == "Checks skipped.", "Skipping the checks did not clear the previous answers");
  activate("checklist-direction", KeyCode::Up);
  require(checklist.computed_style().direction == Direction::Ltr, "The native select did not restore left-to-right direction");

  click(overlays_button);
  require(element("overlays").has_layout() && !element("forms").is_visible() && scroll.scroll_y() == 0,
          "Clicking Overlays after using the form did not show the start of the category");
  auto &tooltip_trigger = element("shortcut-trigger");
  send(Event::mouse_move(tooltip_trigger.absolute_x() + tooltip_trigger.width() / 2,
                         tooltip_trigger.absolute_y() + tooltip_trigger.height() / 2));
  check(host.pump_once(0));
  require(element("shortcut-help").is_visible(), "Tooltip did not appear on hover");
  send(Event::mouse_move(0, 0));
  check(host.pump_once(0));
  require(!element("shortcut-help").is_visible(), "Tooltip did not hide when the pointer left");
  box.set_focus(&element("export-format"));
  key(KeyCode::Tab);
  check(host.pump_once(0));
  require(box.focused_element() == &tooltip_trigger && element("shortcut-help").is_visible(),
          "Tabbing to Copy did not show the tooltip");
  key(KeyCode::Tab);
  check(host.pump_once(0));
  require(!element("shortcut-help").is_visible(), "Tooltip did not hide when keyboard focus left Copy");
  activate("toggle-details");
  require(element("release-details").is_visible() && element("toggle-details").attribute("aria-expanded") &&
          *element("toggle-details").attribute("aria-expanded") == "true", "Accordion did not expand");
  activate("toggle-details");
  require(!element("release-details").is_visible(), "Accordion did not collapse");
  auto &trigger = element("open-dialog");
  auto &overlay = element("review-overlay");
  auto &dialog = element("review-dialog");
  auto &cancel = element("cancel-review");
  auto &confirm = element("confirm-review");
  auto &review_status = element("review-status");
  auto &clear_review_trigger = element("open-clear-review");
  require(clear_review_trigger.has_state("disabled"), "The gallery can clear a review before marking it reviewed");
  auto &toast = *element("saved-toast").widget_as<ToastWidget>();
  const auto require_dialog_closed = [&] {
    require(!overlay.is_visible() && box.focused_element() == &trigger &&
            !scroll.has_attribute("inert") && !element("gallery-header").has_attribute("inert"),
            "Closing the dialog did not restore the gallery and its trigger focus");
  };

  activate("show-toast");
  require(toast.is_visible() && toast.message() == "Release notification received.",
          "The notification example did not show its toast");
  activate("open-dialog");
  require(overlay.is_visible() && box.focused_element() == &cancel,
          "Opening the review dialog did not focus Cancel");
  require(dialog.width() <= 400 && dialog.absolute_x() >= 15 &&
          dialog.absolute_x() + dialog.width() <= root.width() - 15 &&
          cancel.absolute_y() == confirm.absolute_y() &&
          confirm.absolute_y() + confirm.height() <= dialog.absolute_y() + dialog.height(),
          "The review dialog or its actions do not fit in the window");
  key(KeyCode::Tab, static_cast<int>(KeyMod::Shift));
  require(box.focused_element() == &confirm, "Shift+Tab escaped the dialog");
  key(KeyCode::Tab);
  require(box.focused_element() == &cancel, "Tab escaped the dialog");
  key(KeyCode::Escape);
  check(host.pump_once(0));
  require_dialog_closed();
  require(review_status.text() == "Version 2.4 is awaiting review.", "Escape committed the review");

  click(trigger);
  click(element("theme-toggle"));
  require_dialog_closed();
  require(element("theme-toggle").text() == "Light", "Clicking the backdrop activated the theme button");
  activate("open-dialog");
  click(cancel);
  require_dialog_closed();
  require(review_status.text() == "Version 2.4 is awaiting review.", "Cancel committed the review");

  activate("open-dialog");
  key(KeyCode::Tab);
  require(box.focused_element() == &confirm, "Tab did not reach Mark reviewed");
  key(KeyCode::Space);
  check(host.pump_once(0));
  require_dialog_closed();
  require(review_status.text() == "Version 2.4 reviewed." && toast.is_visible() &&
          toast.message() == review_status.text(), "Confirming the review did not update its status and toast");

  auto &dropdown = *element("export-format").widget_as<DropdownWidget>();
  activate("export-format");
  require(dropdown.is_open(), "Dropdown did not open");
  key(KeyCode::Down);
  key(KeyCode::Escape);
  check(host.pump_once(0));
  require(!dropdown.is_open() && dropdown.selected_value().empty(), "Escape selected a dropdown option");
  activate("export-format");
  key(KeyCode::Down);
  key(KeyCode::Down);
  key(KeyCode::Enter);
  check(host.pump_once(0));
  require(!dropdown.is_open() && dropdown.selected_value() == "JSON", "Dropdown did not skip disabled PDF");

  auto &popover = element("share-options");
  auto &popover_trigger = element("open-share-options");
  activate("open-share-options");
  const float popover_gap = popover_trigger.absolute_y() - (popover.absolute_y() + popover.height());
  require(popover.is_visible() && popover.width() > 180 && popover.absolute_x() >= 0 &&
          popover.absolute_x() + popover.width() <= root.width() &&
          popover.absolute_y() >= scroll.absolute_y() && popover_gap >= 4 && popover_gap <= 12,
          "The popover did not open above its trigger inside the examples viewport");
  key(KeyCode::Tab);
  auto &artifacts = element("share-artifacts");
  require(box.focused_element() == &artifacts, "Tab did not reach the popover setting");
  key(KeyCode::Space);
  key(KeyCode::Escape);
  check(host.pump_once(0));
  require(!artifacts.widget_as<SwitchWidget>()->is_checked() && !popover.is_visible() &&
          box.focused_element() == &popover_trigger, "Escape did not dismiss the popover and preserve its setting");
  click(popover_trigger);
  require(popover.is_visible(), "Clicking the trigger did not reopen the popover");
  click(overlays_button);
  require(!popover.is_visible(), "Clicking outside did not dismiss the popover");
  if (root.width() <= 320) {
    scroll.set_scroll_offset(0, scroll.max_scroll_y());
    check(host.pump_once(0));
    activate("open-share-options");
    const float gap = popover.absolute_y() - (popover_trigger.absolute_y() + popover_trigger.height());
    require(popover.is_visible() && gap >= 4 && gap <= 12 &&
            popover.absolute_y() + popover.height() <= scroll.absolute_y() + scroll.height(),
            "The popover did not open below a trigger near the top of the viewport");
    key(KeyCode::Escape);
    check(host.pump_once(0));
  }
  activate("open-share-options");
  key(KeyCode::Tab);
  key(KeyCode::Tab);
  require(box.focused_element() == &element("close-share-options"), "Tab did not reach Done");
  key(KeyCode::Enter);
  check(host.pump_once(0));
  require(!popover.is_visible() && box.focused_element() == &popover_trigger, "Done did not dismiss the popover");

  auto &command_query = element("command-query");
  auto &command_result = element("command-result");
  auto &command_channel = element("command-channel");
  key(KeyCode::Tab);
  key(KeyCode::Tab);
  require(box.focused_element() == &command_query, "Tab did not reach the command search");
  send(Event::text_input("CHANNEL"));
  check(host.pump_once(0));
  require(command_channel.is_visible() && !element("command-project").is_visible() &&
          !element("command-review").is_visible(), "Command search did not filter names case-insensitively");
  key(KeyCode::Down);
  require(box.focused_element() == &command_channel, "Down Arrow did not focus the matching command");
  key(KeyCode::Up);
  require(box.focused_element() == &command_query, "Up Arrow did not return to the command search");
  key(KeyCode::Down, static_cast<int>(KeyMod::CapsLock));
  require(box.focused_element() == &command_channel, "Caps Lock blocked command navigation");
  key(KeyCode::Enter);
  check(host.pump_once(0));
  require(command_result.is_visible() && command_result.text() == "Release channel is Stable." &&
          box.focused_element() == &command_query, "The command did not show the release channel and refocus the search");
  require(command_result.absolute_y() >= scroll.absolute_y() &&
          command_result.absolute_y() + command_result.height() <= scroll.absolute_y() + scroll.height(),
          "The command output is outside the visible examples viewport");
  key(KeyCode::Escape);
  require(box.focused_element() == &command_query && element("command-review").is_visible(),
          "Escape did not restore the unfiltered command search");
  send(Event::text_input("unmatched"));
  key(KeyCode::Enter);
  check(host.pump_once(0));
  require(element("command-empty").is_visible() && !command_result.is_visible(),
          "The empty search ran a command or omitted the empty state");
  key(KeyCode::Escape);
  send(Event::text_input("review"));
  key(KeyCode::Enter);
  check(host.pump_once(0));
  require(command_result.is_visible() && command_result.text() == review_status.text(),
          "Enter did not run the matching command from the search field");

  auto &sheet_trigger = element("open-release-sheet");
  auto &sheet_overlay = element("release-sheet-overlay");
  auto &sheet = element("release-sheet");
  auto &close_sheet = element("close-release-sheet");
  auto &notes_trigger = element("toggle-sheet-notes");
  auto &sheet_notes = element("sheet-notes");
  activate("open-release-sheet");
  require(sheet_overlay.is_visible() && box.focused_element() == &close_sheet && !sheet_notes.is_visible() &&
          sheet.absolute_y() == 0 && sheet.height() == root.height() &&
          sheet.absolute_x() + sheet.width() == root.width(), "The sheet did not open against the right edge");
  require(element("sheet-project").text() == "Release workspace lab" && element("sheet-channel").text() == "Stable" &&
          element("sheet-schedule").text() == date_status.text() && element("sheet-review").text() == review_status.text(),
          "The release sheet did not show current values from the gallery");
  key(KeyCode::Tab, static_cast<int>(KeyMod::Shift));
  require(box.focused_element() == &notes_trigger, "Shift+Tab escaped the sheet");
  key(KeyCode::Space);
  check(host.pump_once(0));
  require(sheet_notes.is_visible() && notes_trigger.text() == "Hide release notes", "The sheet notes did not expand");
  key(KeyCode::Tab);
  require(box.focused_element() == &close_sheet, "Tab escaped the sheet");
  click(notes_trigger);
  require(!sheet_notes.is_visible() && notes_trigger.text() == "Show release notes", "Clicking did not collapse the sheet notes");
  key(KeyCode::Escape);
  check(host.pump_once(0));
  require(!sheet_overlay.is_visible() && box.focused_element() == &sheet_trigger && !scroll.has_attribute("inert"),
          "Escape did not dismiss the sheet and restore trigger focus");

  auto &alert_overlay = element("clear-review-overlay");
  auto &alert_dialog = element("clear-review-dialog");
  auto &cancel_clear = element("cancel-clear-review");
  auto &confirm_clear = element("confirm-clear-review");
  activate("open-clear-review");
  require(alert_overlay.is_visible() && box.focused_element() == &cancel_clear &&
          alert_dialog.attribute("role") && *alert_dialog.attribute("role") == "alertdialog",
          "Clear review did not open a labelled alert dialog with focus on Cancel");
  click(element("theme-toggle"));
  require(alert_overlay.is_visible() && box.focused_element() == &cancel_clear &&
          review_status.text() == "Version 2.4 reviewed.", "Clicking the alert backdrop dismissed or committed the reset");
  key(KeyCode::Escape);
  check(host.pump_once(0));
  require(!alert_overlay.is_visible() && box.focused_element() == &clear_review_trigger &&
          review_status.text() == "Version 2.4 reviewed.", "Dismissing the alert changed the review");
  activate("open-clear-review");
  key(KeyCode::Tab);
  require(box.focused_element() == &confirm_clear, "Tab did not reach the alert confirmation");
  key(KeyCode::Enter);
  check(host.pump_once(0));
  require(!alert_overlay.is_visible() && box.focused_element() == &trigger && clear_review_trigger.has_state("disabled") &&
          review_status.text() == "Version 2.4 is awaiting review." && toast.message() == "Release review cleared.",
          "Confirming the alert did not clear the review and return to Review release");

  activate("open-release-sheet");
  require(element("sheet-review").text() == review_status.text(), "The reopened sheet showed a stale review status");
  send(Event::mouse_down(8, 8));
  send(Event::mouse_up(8, 8));
  check(host.pump_once(0));
  require(!sheet_overlay.is_visible() && box.focused_element() == &sheet_trigger,
          "Clicking outside the sheet did not close it and restore focus");
  for (int frame = 0; frame < 16 && toast.is_visible(); ++frame) check(host.pump_once(0.25));
  require(!toast.is_visible(), "The review confirmation toast did not time out");

  auto &file_trigger = element("artifact-file-trigger");
  auto &view_trigger = element("artifact-view-trigger");
  auto &file_menu = element("artifact-file-menu");
  auto &view_menu = element("artifact-view-menu");
  auto &archive = element("artifact-context");
  auto &context_menu = element("artifact-context-menu");
  auto &context_manifest = element("artifact-context-manifest");
  auto &manifest_overlay = element("manifest-overlay");
  auto &manifest = element("manifest-drawer");
  auto &manifest_done = element("close-manifest");

  box.set_focus(&file_trigger);
  key(KeyCode::Right);
  require(box.focused_element() == &view_trigger && file_trigger.tab_index == -1 && view_trigger.tab_index == 0,
          "Right Arrow did not move the menubar tab stop to View");
  key(KeyCode::Down);
  check(host.pump_once(0));
  require(view_menu.is_visible() && box.focused_element() == &element("artifact-view-build"),
          "Down Arrow did not open the View menu and focus its first item");
  const float archive_scroll = scroll.scroll_y();
  key(KeyCode::End);
  require(box.focused_element() == &element("artifact-view-target"), "End did not focus the last menu item");
  key(KeyCode::Home);
  require(box.focused_element() == &element("artifact-view-build") && scroll.scroll_y() == archive_scroll,
          "Home moved the gallery instead of just moving focus within the menu");
  key(KeyCode::Enter);
  check(host.pump_once(0));
  require(element("artifact-build").is_visible() && !view_menu.is_visible() && box.focused_element() == &view_trigger &&
          element("artifact-view-build").attribute("aria-checked") &&
          *element("artifact-view-build").attribute("aria-checked") == "true", "The View menu did not toggle the build ID");
  key(KeyCode::Left);
  key(KeyCode::Down);
  check(host.pump_once(0));
  require(file_menu.is_visible() && box.focused_element() == &element("artifact-file-manifest"),
          "Left and Down did not open the File menu");
  key(KeyCode::Right);
  check(host.pump_once(0));
  require(!file_menu.is_visible() && view_menu.is_visible() && box.focused_element() == &element("artifact-view-build"),
          "Right Arrow did not switch the open menu to View");
  key(KeyCode::Tab);
  check(host.pump_once(0));
  require(!view_menu.is_visible() && box.focused_element() == &archive, "Tab did not leave and close the menubar popup");

  activate("artifact-view-trigger");
  click(element("artifact-view-target"));
  require(element("artifact-target").is_visible() && !view_menu.is_visible() && box.focused_element() == &view_trigger,
          "A pointer click did not reach the View menu above the archive row");
  box.set_focus(&archive);
  key(KeyCode::F10, static_cast<int>(KeyMod::Shift));
  check(host.pump_once(0));
  require(context_menu.is_visible() && box.focused_element() == &context_manifest,
          "Shift+F10 did not open the archive context menu");
  key(KeyCode::Escape);
  check(host.pump_once(0));
  require(!context_menu.is_visible() && box.focused_element() == &archive,
          "Escape did not dismiss the context menu and restore focus to the archive");

  const float archive_right = archive.absolute_x() + archive.width() - 6;
  const float archive_top = archive.absolute_y() + 6;
  send(Event::mouse_down(archive_right, archive_top, MouseButton::Right));
  send(Event::mouse_up(archive_right, archive_top, MouseButton::Right));
  check(host.pump_once(0));
  require(context_menu.is_visible() && context_menu.absolute_y() >= scroll.absolute_y() &&
          context_menu.absolute_x() + context_menu.width() <= root.width() &&
          context_menu.absolute_y() + context_menu.height() <= scroll.absolute_y() + scroll.height(),
          "Right-click did not place the context menu within the visible gallery");
  const float menu_item_x = context_manifest.absolute_x() + context_manifest.width() / 2;
  const float menu_item_y = context_manifest.absolute_y() + context_manifest.height() / 2;
  send(Event::mouse_down(menu_item_x, menu_item_y, MouseButton::Right));
  send(Event::mouse_up(menu_item_x, menu_item_y, MouseButton::Right));
  check(host.pump_once(0));
  require(context_menu.is_visible() && !manifest_overlay.is_visible(), "A secondary click activated a menu item");
  click(context_manifest);
  require(manifest_overlay.is_visible() && !context_menu.is_visible() && scroll.has_attribute("inert") &&
          box.focused_element() == &manifest_done && manifest.absolute_y() + manifest.height() >= root.height() - 1,
          "Preview manifest did not open a bottom drawer and focus Done");
  key(KeyCode::Tab);
  require(box.focused_element() == &element("copy-manifest-filename"), "Tab escaped the modal drawer");
  key(KeyCode::Escape);
  check(host.pump_once(0));
  require(!manifest_overlay.is_visible() && box.focused_element() == &archive && !scroll.has_attribute("inert"),
          "Escape did not close the drawer and restore the archive focus. Focus is on " +
          (box.focused_element() ? box.focused_element()->element_id_text() : "no element") +
          (manifest_overlay.is_visible() ? ", drawer is visible" : ", drawer is hidden") +
          (scroll.has_attribute("inert") ? ", background is inert" : ""));

  activate("artifact-file-trigger");
  key(KeyCode::Enter);
  check(host.pump_once(0));
  require(manifest_overlay.is_visible(), "The File menu did not open the same manifest drawer");
  send(Event::mouse_down(8, 8));
  send(Event::mouse_up(8, 8));
  check(host.pump_once(0));
  require(!manifest_overlay.is_visible() && box.focused_element() == &file_trigger,
          "Clicking the drawer backdrop did not restore focus to File");

  activate("artifact-actions-trigger", KeyCode::Space);
  require(context_menu.is_visible() && box.focused_element() == &context_manifest,
          "The Actions button did not open the context menu");
  key(KeyCode::Escape);
  check(host.pump_once(0));
  require(!context_menu.is_visible() && box.focused_element() == &element("artifact-actions-trigger"),
          "Closing the context menu from Actions did not restore its trigger");

  click(foundations_button);
  auto &workspace_menu_trigger = element("toggle-workspace-menu");
  auto &workspace_menu_links = element("workspace-menu-links");
  auto &workspace_sidebar = element("workspace-sidebar");
  auto &workspace_sidebar_releases = element("sidebar-workspace-releases");
  auto &workspace_view = element("workspace-view");
  auto &workspace_title = element("workspace-page-title");
  auto &workspace_location = element("workspace-location");
  auto &breadcrumb_parent = element("breadcrumb-release-parent");
  require(workspace_title.text() == "Overview" && workspace_sidebar.is_visible() &&
          workspace_location.text() == "Overview", "Workspace navigation did not start on Overview");
  require(compact ? workspace_view.absolute_y() >= workspace_sidebar.absolute_y() + workspace_sidebar.height()
                  : workspace_view.absolute_x() >= workspace_sidebar.absolute_x() + workspace_sidebar.width(),
          "The sidebar overlaps the workspace content");
  activate("toggle-workspace-menu");
  require(workspace_menu_links.is_visible() && workspace_menu_links.absolute_y() >= scroll.absolute_y() &&
          workspace_menu_links.absolute_y() + workspace_menu_links.height() <= scroll.absolute_y() + scroll.height(),
          "The workspace menu did not fit in the examples viewport");
  key(KeyCode::Up);
  require(box.focused_element() == &element("menu-workspace-version"), "Up Arrow did not focus the last workspace item");
  key(KeyCode::Enter);
  check(host.pump_once(0));
  require(!workspace_menu_links.is_visible() && box.focused_element() == &workspace_title &&
          workspace_title.text() == "Version 2.4.0" && workspace_location.text() == "2.4.0" &&
          breadcrumb_parent.is_visible(), "Choosing a menu destination did not update the workspace and breadcrumb");
  require(element("workspace-version-schedule").text() == date_status.text() &&
          element("workspace-version-review").text() == review_status.text() &&
          workspace_sidebar_releases.attribute("aria-current") && *workspace_sidebar_releases.attribute("aria-current") == "location",
          "The version view did not show the current release details and mark its sidebar parent");
  require(workspace_location.absolute_x() + workspace_location.width() <= workspace_view.absolute_x() + workspace_view.width(),
          "The version breadcrumb overflows the workspace");
  auto &version_content = element("workspace-version");
  require(version_content.absolute_y() + version_content.height() <= scroll.absolute_y() + scroll.height(),
          "Opening the version does not reveal its release details");

  auto &release_crumb = element("breadcrumb-workspace-releases");
  box.set_focus(&release_crumb);
  check(host.pump_once(0));
  click(release_crumb);
  require(workspace_title.text() == "Releases" && workspace_location.text() == "Releases" &&
          !breadcrumb_parent.is_visible() && box.focused_element() == &workspace_title,
          "The Releases breadcrumb did not return to its parent page. Current page is " + workspace_title.text() +
          " and focus is on " + (box.focused_element() ? box.focused_element()->element_id_text() : "no element"));
  activate("open-workspace-version", KeyCode::Space);
  require(workspace_title.text() == "Version 2.4.0", "Opening a version from the releases page did not navigate");
  activate("sidebar-workspace-home");
  require(workspace_title.text() == "Overview" && box.focused_element() == &workspace_title &&
          element("workspace-project").text() == "Release workspace lab", "The sidebar did not open the current workspace overview");
  activate("toggle-workspace-sidebar", KeyCode::Space);
  require(!workspace_sidebar.is_visible() && workspace_title.text() == "Overview", "Hiding the sidebar changed the current page");
  activate("toggle-workspace-menu");
  key(KeyCode::Down);
  key(KeyCode::Down);
  require(box.focused_element() == &element("menu-workspace-releases"), "Down Arrow did not move through the workspace menu");
  key(KeyCode::Escape);
  check(host.pump_once(0));
  require(!workspace_menu_links.is_visible() && box.focused_element() == &workspace_menu_trigger &&
          workspace_title.text() == "Overview", "Escape did not close the menu and preserve the current page");
  activate("toggle-workspace-sidebar");
  require(workspace_sidebar.is_visible(), "The sidebar did not reopen");

  auto &metrics = element("metrics-viewport");
  auto &previous_metric = element("previous-metric");
  auto &next_metric = element("next-metric");
  auto &metric_position = element("metric-position");
  auto &downloads_slide = element("downloads-slide");
  auto &duration_slide = element("duration-slide");
  const auto chart_commands = [&](const char *frame_id, const char *chart_id) {
    auto &frame = element(frame_id);
    auto &chart = element(chart_id);
    require(frame.height() > 0 && std::abs(frame.width() - frame.height() * 4.0f / 3.0f) < 1.5f &&
            chart.width() <= frame.width() && chart.height() <= frame.height() &&
            frame.absolute_x() + frame.width() <= metrics.absolute_x() + metrics.width() + 1,
            "The chart did not fit its 4:3 frame");
    require(chart.widget && !chart.attribute("data-chart-error"), "The chart failed to configure its plot");
    RenderCommandList commands(box.renderer_capabilities());
    chart.widget->emit_render_commands(chart, commands);
    return commands;
  };
  require(downloads_slide.is_visible() && !duration_slide.is_visible() &&
          previous_metric.has_state("disabled") && !next_metric.has_state("disabled") &&
          metric_position.text() == "Chart 1 of 2", "The chart carousel did not start on Weekly downloads");
  const auto bars = chart_commands("downloads-frame", "downloads-chart");
  const auto downloads_color = element("downloads-chart").computed_style().get_variable_color("--chart-accent", Color::Black);
  require(std::count_if(bars.commands().begin(), bars.commands().end(), [&](const auto &command) {
    const auto *path = std::get_if<FillPathCommand>(&command);
    return path && path->paint.type == Paint::Type::Solid && path->paint.color == downloads_color;
  }) == 4, "The downloads chart did not draw all four bars in the theme accent");
  box.set_focus(&metrics);
  key(KeyCode::Right);
  check(host.pump_once(0));
  require(!downloads_slide.is_visible() && duration_slide.is_visible() &&
          !previous_metric.has_state("disabled") && next_metric.has_state("disabled") &&
          metric_position.text() == "Chart 2 of 2", "Right Arrow did not advance to Build duration");
  const auto line = chart_commands("duration-frame", "duration-chart");
  require(std::any_of(line.commands().begin(), line.commands().end(), [&](const auto &command) {
    const auto *path = std::get_if<StrokePathCommand>(&command);
    return path && path->paint.type == Paint::Type::Solid && path->paint.color == downloads_color;
  }), "The duration chart did not draw its line in the theme accent");
  key(KeyCode::Right);
  require(metric_position.text() == "Chart 2 of 2", "Right Arrow advanced past the last chart");
  key(KeyCode::Tab);
  require(box.focused_element() == &previous_metric, "Tab did not reach the enabled carousel control. Focus is on " +
          (box.focused_element() ? box.focused_element()->element_id_text() : "no element"));
  key(KeyCode::Space);
  check(host.pump_once(0));
  require(downloads_slide.is_visible() && !duration_slide.is_visible() && box.focused_element() == &metrics,
          "Previous chart did not return to the first chart and restore focus");
  box.set_focus(&next_metric);
  check(host.pump_once(0));
  click(next_metric);
  require(duration_slide.is_visible() && box.focused_element() == &metrics,
          "Clicking Next did not advance the carousel and restore focus");
  box.set_focus(&element("duration-chart"));
  key(KeyCode::Left);
  check(host.pump_once(0));
  require(downloads_slide.is_visible() && !duration_slide.is_visible() && box.focused_element() == &metrics,
          "Left Arrow did not return to Weekly downloads and keep focus inside the carousel");

  auto &code_block = element("gallery-code-text");
  require(code_block.text().find("`\n  --target shadcn_gallery\n\nslate test") != std::string::npos &&
          code_block.computed_style().font_family == "monospace" && code_block.height() >= 5 * 19,
          "The code block did not preserve the displayed commands and line breaks");

  auto &typography = element("typography-example");
  auto &preview = element("typography-preview");
  auto &preview_title = element("typography-preview-title");
  auto &preview_lead = element("typography-preview-lead");
  auto &decrease = element("decrease-preview-size");
  auto &reset = element("reset-preview-size");
  auto &increase = element("increase-preview-size");
  auto &typeface = element("preview-typeface");
  require(reset.text() == "100%" && preview_title.computed_style().font_size == 24,
          "The typography preview did not start at its default size");
  require(reset.absolute_x() >= decrease.absolute_x() + decrease.width() &&
          increase.absolute_x() >= reset.absolute_x() + reset.width() &&
          typeface.absolute_x() + typeface.width() <= preview.absolute_x() + preview.width() &&
          (typeface.absolute_y() >= increase.absolute_y() + increase.height() ||
           typeface.absolute_x() >= increase.absolute_x() + increase.width()),
          "The typography controls overlap or overflow the card");
  box.set_focus(&increase);
  check(host.pump_once(0));
  click(increase);
  require(reset.text() == "110%" && std::abs(preview_title.computed_style().font_size - 26.4f) < 0.1f &&
          std::abs(preview_lead.computed_style().font_size - 17.6f) < 0.1f &&
          std::abs(preview.computed_style().font_size - 15.4f) < 0.1f,
          "The size buttons did not scale all levels of the preview at " + reset.text() + " (title " +
          std::to_string(preview_title.computed_style().font_size) + ", lead " +
          std::to_string(preview_lead.computed_style().font_size) + ", body " +
          std::to_string(preview.computed_style().font_size) + ")");
  activate("preview-typeface", KeyCode::Space);
  gUIkits::graphics::TextMetrics narrow, wide;
  const auto &title_style = preview_title.computed_style();
  require(typeface.attribute("aria-pressed") && *typeface.attribute("aria-pressed") == "true" &&
          title_style.font_family == "monospace" &&
          box.measure_text("iiii", title_style.font_family, title_style.font_size, true, narrow) &&
          box.measure_text("WWWW", title_style.font_family, title_style.font_size, true, wide) &&
          std::abs(narrow.width - wide.width) < 0.1f, "The toggle did not apply a monospace typeface");
  key(KeyCode::Right);
  require(reset.text() == "110%", "A preview shortcut ran while focus was on the typeface button");
  key(KeyCode::Tab);
  require(box.focused_element() == &preview, "Tab did not focus the typography preview");
  for (int step = 0; step < 4; ++step) key(KeyCode::Right);
  check(host.pump_once(0));
  require(reset.text() == "140%" && increase.has_state("disabled") &&
          preview.absolute_x() + preview.width() <= typography.absolute_x() + typography.width() &&
          preview_title.absolute_x() + preview_title.width() <= preview.absolute_x() + preview.width(),
          "Right Arrow did not stop enlarging the preview at 140% or the preview overflowed");
  for (int step = 0; step < 7; ++step) key(KeyCode::Left);
  check(host.pump_once(0));
  require(reset.text() == "80%" && decrease.has_state("disabled") && !increase.has_state("disabled"),
          "Left Arrow did not stop shrinking the preview at 80%");
  key(KeyCode::Num0);
  check(host.pump_once(0));
  require(reset.text() == "100%" && !decrease.has_state("disabled") && preview_title.computed_style().font_size == 24,
          "0 did not restore the original preview size");
  activate("decrease-preview-size");
  require(reset.text() == "90%", "Enter did not decrease the preview size");
  activate("reset-preview-size");
  require(reset.text() == "100%", "Enter did not reset the preview size");
  click(typeface);
  require(typeface.attribute("aria-pressed") && *typeface.attribute("aria-pressed") == "false" &&
          preview_title.computed_style().font_family == "sans-serif", "The toggle did not restore the default typeface");

  auto &discussion = element("discussion-viewport");
  auto &discussion_first = element("discussion-first-message");
  auto &discussion_status = element("discussion-status");
  auto &jump_latest = element("jump-discussion-latest");
  auto &add_update = element("add-discussion-update");
  auto &attachment = element("discussion-attachment");
  auto &report_button = element("toggle-discussion-report");
  auto &report = element("discussion-report");
  const auto at_latest = [&] { return std::abs(discussion.scroll_y() - discussion.max_scroll_y()) <= 1; };
  require(discussion.max_scroll_y() > 0 && at_latest() && jump_latest.has_state("disabled") &&
          !element("discussion-update-one").is_visible(), "The discussion did not open at the latest seeded message");
  require(attachment.height() <= 86 && attachment.width() >= 190 &&
          report_button.width() >= 60 &&
          report_button.absolute_x() + report_button.width() <= attachment.absolute_x() + attachment.width(),
          "The attachment or its preview button overflowed the message");

  activate("toggle-discussion-report");
  require(report.is_visible() && report.text().find("Upgrade from 2.3.1: passed") != std::string::npos &&
          report_button.attribute("aria-expanded") && *report_button.attribute("aria-expanded") == "true" &&
          box.focused_element() == &report_button &&
          report.absolute_y() >= discussion.absolute_y() &&
          report.absolute_y() + report.height() <= discussion.absolute_y() + discussion.height() + 1,
          "The attachment preview did not open inside the transcript without moving focus. Report: " + report.text() +
          ", y=" + std::to_string(report.absolute_y()) + ", height=" + std::to_string(report.height()) +
          ", viewport y=" + std::to_string(discussion.absolute_y()) + ", scroll=" + std::to_string(discussion.scroll_y()) +
          ", focus=" + (box.focused_element() ? box.focused_element()->element_id_text() : "none"));
  click(report_button);
  require(!report.is_visible() && report_button.attribute("aria-expanded") &&
          *report_button.attribute("aria-expanded") == "false", "The attachment preview did not close");

  box.set_focus(&discussion);
  key(KeyCode::End);
  key(KeyCode::Home);
  check(host.pump_once(0));
  require(discussion.scroll_y() == 0 && !jump_latest.has_state("disabled"), "Home did not reveal older messages");
  const float first_position = discussion_first.absolute_y() - discussion.absolute_y();
  activate("add-discussion-update");
  require(element("discussion-update-one").is_visible() && discussion_status.text() == "1 unread update" &&
          discussion.scroll_y() == 0 && discussion_first.absolute_y() - discussion.absolute_y() == first_position,
          "The first incoming update moved the reader away from earlier messages");
  click(add_update);
  require(element("discussion-update-two").is_visible() && discussion_status.text() == "2 unread updates" &&
          discussion.scroll_y() == 0, "The next incoming update did not preserve the reading position and increment unread count");
  activate("jump-discussion-latest", KeyCode::Space);
  require(at_latest() && discussion_status.text().empty() && box.focused_element() == &discussion,
          "Jump to latest did not clear the unread status and focus the transcript at the newest message");

  const auto last_offset = discussion.scroll_y();
  activate("add-discussion-update");
  require(element("discussion-update-three").is_visible() && discussion.scroll_y() > last_offset && at_latest() &&
          discussion_status.text().empty() && jump_latest.has_state("disabled") && add_update.has_state("disabled"),
          "An incoming update at the live edge did not keep the newest message visible");
  send(Event::mouse_wheel(discussion.absolute_x() + discussion.width() / 2,
                          discussion.absolute_y() + discussion.height() / 2, 0, 2));
  check(host.pump_once(0));
  require(!at_latest() && !jump_latest.has_state("disabled"), "Wheel scrolling did not leave the live edge");

  auto &trace_owner = element("trace-owner-trigger");
  auto &owner_preview = element("trace-owner-preview");
  auto &owner_name = element("trace-owner-name");
  auto &trace_list = element("trace-list");
  auto &trace_divider = element("trace-divider");
  auto &trace_output = element("trace-output");
  auto &trace_heading = element("trace-output-heading");
  auto &trace_result = element("trace-output-result");
  auto &trace_log = element("trace-output-log");
  auto &smoke_step = element("trace-smoke");
  auto &package_step = element("trace-package");
  scroll.set_scroll_offset(0, scroll.max_scroll_y());
  check(host.pump_once(0));
  require(!owner_preview.is_visible() && trace_heading.text() == "Restore dependencies" &&
          trace_log.text().find("restored from cache") != std::string::npos, "The release inspector did not start on the first trace step");
  send(Event::mouse_move(trace_owner.absolute_x() + trace_owner.width() / 2,
                         trace_owner.absolute_y() + trace_owner.height() / 2));
  check(host.pump_once(0));
  require(owner_preview.is_visible() && owner_preview.absolute_x() >= 0 &&
          owner_preview.absolute_x() + owner_preview.width() <= root.width() &&
          owner_preview.absolute_y() >= scroll.absolute_y() &&
          owner_preview.absolute_y() + owner_preview.height() <= scroll.absolute_y() + scroll.height() &&
          owner_name.absolute_y() >= owner_preview.absolute_y() &&
          owner_name.absolute_y() + owner_name.height() <= owner_preview.absolute_y() + owner_preview.height(),
          "Hover did not open the owner preview inside the gallery viewport");
  send(Event::mouse_move(owner_preview.absolute_x() + owner_preview.width() / 2,
                         owner_preview.absolute_y() + owner_preview.height() / 2));
  require(owner_preview.is_visible(), "Moving the pointer over the owner preview hid it");
  send(Event::mouse_move(2, 2));
  check(host.pump_once(0));
  require(!owner_preview.is_visible(), "Moving the pointer away left the unpinned preview visible");
  box.set_focus(&trace_owner);
  check(host.pump_once(0));
  require(owner_preview.is_visible() && trace_owner.attribute("aria-expanded") &&
          *trace_owner.attribute("aria-expanded") == "true", "Keyboard focus did not open the owner preview");
  key(KeyCode::Escape);
  check(host.pump_once(0));
  require(!owner_preview.is_visible() && box.focused_element() == &trace_owner, "Escape did not dismiss the owner preview in place");
  key(KeyCode::Enter);
  key(KeyCode::Tab);
  check(host.pump_once(0));
  require(owner_preview.is_visible() && box.focused_element() == &element("trace-dependencies"),
          "Pinning the owner preview did not keep it open while focus moved into the trace");

  activate("trace-smoke");
  require(trace_heading.text() == "Smoke test" && trace_result.text() == "Failed after 3.3 seconds" &&
          trace_log.text().find("upgrade fixture: MISSING") != std::string::npos &&
          smoke_step.attribute("aria-current") && *smoke_step.attribute("aria-current") == "true" &&
          !element("trace-dependencies").attribute("aria-current"), "The failed trace step did not show and mark its output");
  box.set_focus(&package_step);
  check(host.pump_once(0));
  click(package_step);
  require(!owner_preview.is_visible() && trace_heading.text() == "Package preview" &&
          trace_log.text().find("manifest generated") != std::string::npos, "Clicking a trace step did not close the preview and update the output");

  const auto trace_extent = [&] { return compact ? trace_list.height() : trace_list.width(); };
  require(trace_divider.attribute("aria-orientation") &&
          *trace_divider.attribute("aria-orientation") == (compact ? "horizontal" : "vertical") &&
          trace_divider.attribute("aria-valuenow") && *trace_divider.attribute("aria-valuenow") == "44",
          "The separator did not report the current panel layout and size");
  const auto initial_trace_size = trace_extent();
  activate("trace-divider", compact ? KeyCode::Down : KeyCode::Right);
  require(trace_extent() > initial_trace_size && *trace_divider.attribute("aria-valuenow") == "48",
          "The resize arrow did not increase the trace panel size");
  const auto outer_scroll = scroll.scroll_y();
  key(KeyCode::Home);
  check(host.pump_once(0));
  require(trace_extent() < initial_trace_size && *trace_divider.attribute("aria-valuenow") == "36" &&
          scroll.scroll_y() == outer_scroll, "Home did not set the minimum without scrolling the gallery");
  key(KeyCode::End);
  check(host.pump_once(0));
  require(*trace_divider.attribute("aria-valuenow") == "64", "End did not set the maximum panel size");
  const float maximum_trace_size = trace_extent();
  const float divider_x = trace_divider.absolute_x() + trace_divider.width() / 2;
  const float divider_y = trace_divider.absolute_y() + trace_divider.height() / 2;
  const float drag_x = divider_x - (compact ? 0 : 50);
  const float drag_y = divider_y - (compact ? 50 : 0);
  send(Event::mouse_down(divider_x, divider_y));
  require(box.capturing_element() == &trace_divider, "The divider did not capture the drag");
  send(Event::mouse_move(drag_x, drag_y));
  send(Event::mouse_up(drag_x, drag_y));
  check(host.pump_once(0));
  require(trace_extent() < maximum_trace_size && box.capturing_element() != &trace_divider &&
          (compact ? trace_output.absolute_y() >= trace_divider.absolute_y() + trace_divider.height()
                   : trace_output.absolute_x() >= trace_divider.absolute_x() + trace_divider.width()),
          "Dragging the divider did not resize and release it while keeping both panels separate");

  check(host.request_close());
  check(host.pump_once(0));
}

} // namespace

int main(int, char **argv) {
  try {
    const auto assets = std::filesystem::absolute(argv[0]).parent_path();
    for (const int width : {1120, 440, 320}) {
      auto host = shadcn_gallery::open(assets, width, false);
      verify(*host, width <= 720);
    }
    std::cout << "Shadcn gallery passed layout, navigation, release history, scheduling, forms, checklist, overlays, menus, drawer, command, charts, code, typography, verification, discussion, and inspector checks\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "Shadcn gallery: " << error.what() << '\n';
    return 1;
  }
}
