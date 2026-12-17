#pragma once

#include <string>

namespace gUIkits {
namespace examples {

const std::string DEMO_STYLES = R"tw([
  {"targets":[[{"id":"root"}]],"apply":"w-full h-full flex flex-row","set":[["--bg-app","15, 23, 42, 255"],["--bg-panel","30, 41, 59, 255"],["--bg-card","51, 65, 85, 255"],["--bg-input","15, 23, 42, 255"],["--text-main","248, 250, 252, 255"],["--text-muted","148, 163, 184, 255"],["--primary","59, 130, 246, 255"],["--primary-hover","37, 99, 235, 255"],["--success","34, 197, 94, 255"],["--danger","239, 68, 68, 255"],["--warning","234, 179, 8, 255"],["--border","71, 85, 105, 255"],["font-family","NotoSansSC"],["font-size","14"],["--bg","15, 23, 42, 255"]]},
  {"targets":[[{"id":"sidebar"}]],"apply":"w-[240px] h-full box-border shrink-0 p-[20px] gap-[10px] flex flex-col overflow-y-auto","set":[["--bg","30, 41, 59, 255"],["box-shadow","2 0 10 rgba(0,0,0,0.3)"]]},
  {"targets":[[{"id":"main-content"}]],"apply":"min-w-[0] h-full box-border p-[28px] gap-[24px] flex overflow-auto","set":[["flex","1 1 0px"],["flex-direction","column"],["--bg","15, 23, 42, 255"]]},
  {"targets":[[{"class":["brand"]}]],"apply":"text-[24] h-[60] w-full box-border flex items-center","set":[["--text-color","var(--text-main)"],["padding","0 0 20 0"]]},
  {"targets":[[{"id":"view-header"}]],"apply":"flex flex-wrap items-center shrink-0 w-full gap-[12px]"},
  {"targets":[[{"id":"view-title"}]],"apply":"h-[36px] min-w-[0] max-w-[100%]","set":[["flex","1 0 260px"]]},
  {"targets":[[{"id":"view-container"}]],"apply":"w-full min-w-[0] shrink-0 flex flex-col"},
  {"targets":[[{"class":["view-pane"]}]],"apply":"w-full min-w-[0] shrink-0 flex flex-col gap-[24]"},
  {"targets":[[{"class":["gallery-grid"]}]],"apply":"grid gap-[16px]","set":[["grid-template-columns","repeat(auto-fit, minmax(280px, 1fr))"],["align-items","start"]]},
  {"targets":[[{"class":["card"]}]],"apply":"p-[20] rounded-[12] gap-[16] flex flex-col w-full min-w-[0]","set":[["--bg","var(--bg-card)"],["box-shadow","0 4 6 rgba(0,0,0,0.2)"],["box-sizing","border-box"]]},
  {"targets":[[{"class":["card-title"]}]],"apply":"text-[16] h-[20]","set":[["--text-color","var(--text-muted)"]]},
  {"targets":[[{"class":["card-row"]}]],"apply":"flex flex-wrap items-center gap-[12] min-h-[40px]"},
  {"targets":[[{"tag":"button"}]],"apply":"h-[36] rounded-[6] text-[13]","set":[["padding","0 16 0 16"],["--bg","var(--primary)"],["--text-color","255,255,255,255"],["box-shadow","0 1 2 rgba(0,0,0,0.1)"]]},
  {"targets":[[{"tag":"button","class":["ghost"]}]],"set":[["--bg","255,255,255,10"],["--text-color","var(--text-main)"]]},
  {"targets":[[{"tag":"button","class":["success"]}]],"set":[["--bg","var(--success)"]]},
  {"targets":[[{"tag":"button","class":["danger"]}]],"set":[["--bg","var(--danger)"]]},
  {"targets":[[{"tag":"label"}]],"apply":"text-[13] w-[100] h-[24]","set":[["--text-color","var(--text-muted)"]]},
  {"targets":[[{"id":"backend-status"}]],"apply":"min-w-[0] max-w-[100%]","set":[["flex","0 1 224px"],["--text-overflow","ellipsis"]]},
  {"targets":[[{"id":"search-box"}]],"apply":"w-[224px] max-w-[100%] box-border"},
  {"targets":[[{"tag":"input"}]],"apply":"bg-[var(--bg-input)] rounded-[6] h-[36] w-[200] text-[13]","set":[["--text-color","var(--text-main)"],["padding","8 12 8 12"],["box-shadow","0 0 0 1 rgba(71,85,105,1.0)"],["--input-bg","var(--bg-input)"],["--input-text","var(--text-main)"]]},
  {"targets":[[{"tag":"textarea"}]],"apply":"box-border bg-[var(--bg-input)] text-[var(--text-main)] text-[13]","set":[["border-width","1px"],["border-style","solid"],["border-color","var(--border)"],["border-radius","6"],["padding","8 12 8 12"],["--textarea-bg","var(--bg-input)"],["--textarea-border","var(--border)"],["--textarea-text","var(--text-main)"],["--textarea-placeholder","var(--text-muted)"]]},
  {"targets":[[{"class":["nav-item"]}]],"apply":"w-full h-[40] shrink-0 box-border rounded-[8] flex items-center","set":[["--bg","255,255,255,0"],["--text-color","var(--text-muted)"],["padding","0 12 0 12"]]},
  {"targets":[[{"class":["nav-item","active"]}]],"set":[["--bg","var(--primary)"],["--text-color","255,255,255,255"]]},
  {"targets":[[{"tag":"divider"}]],"apply":"w-full h-[1]","set":[["--bg","var(--border)"],["margin","10 0 10 0"]]},
  {"targets":[[{"tag":"checkbox"}]],"apply":"h-[20] rounded-[4] bg-[var(--bg-input)] m-[0]","set":[["--checkbox-size","20"],["border-width","1"],["border-color","var(--border)"]]},
  {"targets":[[{"tag":"checkbox","state":["checked"]}]],"apply":"bg-primary border-primary","set":[["--text-color","255,255,255,255"]]},
  {"targets":[[{"tag":"switch"}]],"apply":"h-[24] rounded-[12] bg-[var(--bg-panel)]","set":[["border-width","1"],["border-color","var(--border)"],["transition","all 0.2s"],["--switch-width","44"],["--switch-height","24"],["--switch-bg-off","var(--bg-panel)"],["--switch-bg-on","var(--success)"],["--switch-thumb","255,255,255,255"]]},
  {"targets":[[{"tag":"switch","state":["checked"]}]],"apply":"bg-[var(--success)]","set":[["border-color","var(--success)"]]},
  {"targets":[[{"tag":"slider"}]],"apply":"w-full h-[32]"},
  {"targets":[[{"tag":"slider"},{"via":"parent","tag":"track"}]],"apply":"bg-[var(--bg-panel)]"},
  {"targets":[[{"tag":"slider"},{"via":"parent","tag":"fill"}],[{"tag":"slider"},{"via":"parent","tag":"thumb"}]],"apply":"bg-primary"},
  {"targets":[[{"tag":"progressbar"}]],"apply":"w-full h-[6] rounded-[3]"},
  {"targets":[[{"tag":"progressbar"},{"via":"parent","tag":"track"}]],"apply":"bg-[var(--bg-panel)]"},
  {"targets":[[{"tag":"progressbar"},{"via":"parent","tag":"fill"}]],"apply":"bg-primary"},
  {"targets":[[{"tag":"spinner"}]],"apply":"w-[32] h-[32] shrink-0","set":[["--spinner-color","var(--primary)"],["--spinner-stroke","4"]]},
  {"targets":[[{"tag":"badge"}]],"apply":"min-w-[80px] min-h-[26px] box-border rounded-[12] text-[11]","set":[["padding","4 10 4 10"],["flex-grow","0"],["flex-shrink","0"],["--badge-bg","var(--danger)"],["--badge-text","#ffffff"]]},
  {"targets":[[{"tag":"badge","class":["success"]}]],"set":[["--badge-bg","#166534"]]},
  {"targets":[[{"tag":"avatar"}]],"apply":"w-[56] h-[56]","set":[["--avatar-size","48"],["--avatar-bg","var(--primary)"],["--avatar-text","255,255,255,255"],["--avatar-border","15,23,42,255"],["--avatar-border-width","2"],["--status-size","12"]]},
  {"targets":[[{"class":["avatar-row"]}]],"apply":"flex flex-wrap items-center gap-[12] min-h-[64px]"},
  {"targets":[[{"tag":"tree"}]],"apply":"w-full h-[160] bg-[var(--bg-input)] rounded-[6] p-[8]","set":[["--text-color","var(--text-main)"],["--hover-color","var(--bg-panel)"],["--selected-color","var(--primary)"],["overflow-y","scroll"]]},
  {"targets":[[{"tag":"dropdown"}]],"apply":"w-full h-[36] rounded-[6] bg-[var(--bg-input)] flex items-center","set":[["border-width","1"],["border-color","var(--border)"],["--bg","var(--bg-input)"],["padding","0 12 0 12"],["--text-color","var(--text-main)"]]},
  {"targets":[[{"tag":"table"}]],"apply":"w-full h-[240px] min-h-[240px] box-border bg-[var(--bg-input)] rounded-[8]","set":[["border-width","1"],["border-color","var(--border)"],["--table-bg","var(--bg-input)"],["--table-header-bg","30, 41, 59, 255"],["--table-header-text","148, 163, 184, 255"],["--table-text","var(--text-main)"],["--table-border","var(--border)"],["--table-divider","71, 85, 105, 80"],["--table-hover","255, 255, 255, 12"],["--table-selected","59, 130, 246, 80"],["--table-stripe","255, 255, 255, 5"]]},
  {"targets":[[{"tag":"calendar"}]],"apply":"w-[320] max-w-[100%] h-[340] bg-[var(--bg-input)] rounded-[8] flex","set":[["border-width","1"],["border-color","var(--border)"]]},
  {"targets":[[{"class":["tabs-view"]}]],"apply":"gap-0"},
  {"targets":[[{"class":["tab-content"]}]],"apply":"w-full"},
  {"targets":[[{"class":["tab-page"]}]],"apply":"w-full box-border p-[20] rounded-[12] gap-[16] flex flex-col","set":[["--bg","var(--bg-card)"],["box-shadow","0 4 6 rgba(0,0,0,0.2)"]]},
  {"targets":[[{"tag":"tabs"}]],"apply":"w-full h-[48] flex flex-row bg-[var(--bg-panel)]","set":[["border-bottom-width","1"],["border-color","var(--border)"],["--tabs-bg","var(--bg-panel)"],["--tabs-text","var(--text-muted)"],["--tabs-active-text","var(--primary)"],["--tabs-indicator","var(--primary)"]]},
  {"targets":[[{"tag":"colorpicker"}]],"apply":"w-full h-[160] mt-[10] rounded-[6] bg-[var(--bg-input)]","set":[["border-width","1"],["border-color","var(--border)"]]},
  {"targets":[[{"tag":"toast"}]],"apply":"absolute bottom-[30] right-[30] min-w-[280] p-[16] rounded-[8] bg-[var(--bg-panel)] z-[1000] opacity-0","set":[["box-shadow","0 10 15 rgba(0,0,0,0.3)"],["border-left-width","4"],["border-color","var(--success)"],["--text-color","var(--text-main)"]]},
  {"targets":[[{"tag":"modal"}]],"apply":"absolute top-0 left-0 w-full h-full flex items-center justify-center z-[2000] invisible","set":[["background-color","rgba(0,0,0,0.6)"]]},
  {"targets":[[{"id":"sidebar"}]],"maxWidth":760,"apply":"w-[136px] p-[12px]"},
  {"targets":[[{"id":"main-content"}]],"maxWidth":760,"apply":"p-[16px]"},
  {"targets":[[{"class":["gallery-grid"]}]],"maxWidth":760,"set":[["grid-template-columns","minmax(0, 1fr)"]]},
  {"targets":[[{"id":"sidebar"}]],"maxWidth":420,"apply":"w-[100px] p-[8px]"},
  {"targets":[[{"id":"main-content"}]],"maxWidth":420,"apply":"p-[10px]"},
  {"targets":[[{"class":["card"]}]],"maxWidth":420,"apply":"p-[12px]"},
  {"targets":[[{"class":["hidden"]}]],"apply":"hidden"}
])tw";

const std::string DEMO_STATE_STYLES = R"tw([
  {"targets":[[{"class":["hidden"]}]],"apply":"hidden"},
  {"targets":[[{"class":["tab-page"],"attrs":[["data-state","inactive"]]}]],"apply":"hidden"},
  {"targets":[[{"class":["live-task-row"]}]],"apply":"text-foreground cursor-pointer","set":[["border","1px solid var(--border)"]]},
  {"targets":[[{"class":["live-task-row"],"state":["hover"]}]],"apply":"bg-accent"},
  {"targets":[[{"class":["live-task-row"],"attrs":[["data-state","complete"]]}]],"apply":"text-muted-foreground"}
])tw";

} // namespace examples
} // namespace gUIkits
