# OpenUI 原生组件示例

以下每个代码块都是一个独立的 OpenUI 程序。图库为 `openui` 选择标准预设，配合 ReactUI 使用 gCharts 和 gUIkits 原生扩展。`openui-native` 选择 `OpenUILibrary::Native`。带交互的程序使用 `AgentProtocol::OpenUI`，选择方法和授权流程见[接入指南](openui.md)。示例使用本地数据，图片键由宿主提供。缺少图片时显示替代文本。

运行 `guikits_agent_stream --gallery`，用顶部菜单切换示例。用 **Pause** 和 **Resume** 暂停、继续接收，结束后用 **Replay** 重放当前页。第 2 页逐条更新指标、图表和明细表。第 6 页可以切换实时更新和调整滑杆，第 7 页可以编辑表格并复位，第 8 页可以打开和关闭详情。发送按钮仅在窗口底部预览消息。

## 运行摘要

```openui
root = Stack([intro, state, detail, tags, Separator(), note])
intro = CardHeader("部署进度", "Singapore 🇸🇬")
state = Stack([Tag("运行中", Icon("activity"), "md", "success"), Label("api")], "row", "s")
detail = Card([InlineHeader("版本 2.4", "已部署到两个区域"), TextContent("60%", "large-heavy")])
tags = TagBlock(["v2.4", "Linux", "x64"])
note = Callout("info", "等待检查", "完成后会更新版本状态。")
```

## 一组数据驱动多张图

```openui
root = Stack([header, stats, plots, table])
header = Stack([CardHeader("服务监测"), Tag(@Count(samples) + " 条记录",null,"sm","info")], "row","s","center","between")
stats = Stack([average, peak, usage], "row", "s")
average = Card([TextContent("平均延迟","small"),TextContent(@Round(@Avg(samples.ms),1) + " ms","large-heavy")])
peak = Card([TextContent("最高延迟","small"),TextContent(@Max(samples.ms) + " ms","large-heavy")])
usage = Card([TextContent("平均负载","small"),TextContent(@Round(@Avg(samples.load),1) + "%","large-heavy")])
plots = Tabs([TabItem("latency","延迟",[trend]),TabItem("load","负载",[compare]),TabItem("volume","请求量",[bars])])
trend = LineChart(samples.time, [Series("延迟", samples.ms)], "natural", null, "ms", 176)
compare = AreaChart(samples.time, [Series("负载", samples.load)], "linear", null, "%", 176)
bars = BarChart(samples.time, [Series("请求量", samples.count)], "grouped", null, null, 176)
table = Table([Col("时间", samples.time), Col("延迟", @Each(samples,"s",s.ms + "ms")), Col("负载", @Each(samples,"s",s.load + "%")), Col("请求", samples.count, "number")])
samples = [
  {time:"10:00",ms:48,load:21,count:96},
  {time:"10:01",ms:71,load:37,count:115},
  {time:"10:02",ms:53,load:24,count:102},
  {time:"10:03",ms:78,load:43,count:169},
  {time:"10:04",ms:124,load:72,count:208},
  {time:"10:05",ms:94,load:51,count:174},
  {time:"10:06",ms:62,load:33,count:131},
  {time:"10:07",ms:56,load:29,count:107}
]
```

## 分布与相关性

```openui
root = Stack([rank, scatter, radar, share])
rank = HorizontalBarChart(keys,[Series("数量",counts)])
scatter = ScatterChart([ScatterSeries("请求",[Point(1,42),Point(2,68),Point(3,59)])],"并发","延迟")
radar = RadarChart(keys,[Series("本次",counts),Series("上次",[8,12,15])])
share = PieChart(keys,counts,"donut")
keys = ["A","B","C"]
counts = [12,9,18]
```

## 资源占用

```openui
root = Stack([summary, rings, split, first])
summary = MetricIndicatorInline("39 GB","总计",{direction:"up",value:3})
rings = RadialChart(["日志","缓存","其他"],[12,18,9])
split = SingleStackedBarChart(["日志","缓存","其他"],[12,18,9])
first = Slice("日志",12)
```

## 带临时输入的表单

```openui
root = Stack([heading, details])
heading = TextContent("创建工单","large-heavy")
details = Form("ticket", Buttons([submit, clear]), [who, note, priority, period, channel])
who = FormControl("昵称",Input("user","姓名","text",{required:true},$user))
note = FormControl("描述",TextArea("description","可输入多行",3), "不需要填写密码")
priority = FormControl("优先级",RadioGroup("priority",[RadioItem("正常","按计划处理","normal"),RadioItem("高","优先查看","high")],"normal"))
period = FormControl("天数",Select("days",[SelectItem("7","7 天"),SelectItem("30","30 天")],null,null,$days))
channel = FormControl("到期时间",DatePicker("due","single",null,$date))
submit = Button("生成摘要", @ToAssistant("请查看工单"))
clear = Button("清除昵称",@Reset($user),"secondary")
$user = ""
$days = "7"
$date = "2026-12-31"
```

## 开关、多选与数值区间

区域标签和范围卡片会逐个出现。播放时可暂停观察，接收完成后可以直接点击或用键盘选择。再点一次已选卡片可以清空选择。

```openui
root = Stack([heading, FormControl("监控服务",services), FormControl("采样方式",updates), range, FormControl("区域",colors), FormControl("显示范围",samples), status])
heading = CardHeader("监控筛选","选择服务和区域，可同时选中多个区域")
$services = {api:true,worker:false}
$updates = {live:false}
$window = [10,80]
services = CheckBoxGroup("services",[CheckBoxItem("API","公开接口","api"),CheckBoxItem("Worker","队列","worker")],null,$services)
updates = SwitchGroup("updates",[SwitchItem("实时更新",null,"live")],"clear",$updates)
range = Slider("range","discrete",0,200,5,[10,80],"延迟区间",null,$window)
colors = Chips("regions","multiple",[
    ChipItem("sg","新加坡 🇸🇬"),
    ChipItem("jp","日本 🇯🇵"),
    ChipItem("au","澳大利亚 🇦🇺")
],null,["sg"])
samples = OptionCards("samples","single",[
    OptionCard("all","所有样本","含正常及异常请求"),
    OptionCard("outliers","异常样本","只看超时或失败的请求")
],null,"all")
status = TextContent(($updates.live ? "实时" : "暂停") + " · " + @First($window) + "–" + @Last($window) + " ms")
```

## 可编辑表格

```openui
root = Stack([heading, stock])
heading = CardHeader("仓库补货")
stock = EditableTable("inventory",columns,records)
columns = [{key:"name",header:"品名",type:"text"},{key:"quantity",header:"数量",type:"number"},{key:"status",header:"状态",type:"select",options:[{value:"in",label:"有货"},{value:"out",label:"缺货"}]}]
records = [{id:"a",values:["茶",4,"in"]},{id:"b",values:["咖啡",0,"out"]}]
```

## 分页、步骤和详情

```openui
root = Stack([nav, more, slides, show, dialog])
nav = Tabs([TabItem("status","状态",[Label("已完成")]),TabItem("logs","日志",[Label("无错误")])])
more = Accordion([AccordionItem("plan","操作步骤",[steps])])
steps = Steps([StepsItem("选择来源","选择样本"), StepsItem("核对数据","比较结果")])
slides = Carousel([[TextContent("第一页")],[TextContent("第二页")]])
show = IconButton("详情", Icon("info"), @Set($visible,true))
dialog = Modal("结果",$visible,[TextCallout("success","检查完成","所有样本有效")])
$visible = false
```

## Markdown、代码和图片

```openui
root = Stack([intro, code, image, diagram, gallery])
intro = MarkDownRenderer("### 发布说明\n\n**新加坡** 🇸🇬 的开发者 👩🏽‍💻 已完成首轮测试 👍🏽","card")
code = CodeBlock("cpp","auto value = 42;")
image = Image("项目图标","logo")
diagram = ImageBlock("diagram","架构图")
gallery = ImageGallery([{src:"before",alt:"更新前"},{src:"after",alt:"更新后"}])
```

## 指标和摘要卡片

```openui
root = Stack([snippets, overview, contexts, visuals])
snippets = SnippetCardBlock([SnippetCardItem("prod", IconText(Icon("globe"),null,null,"生产环境"), BoldText("number","99.8%"))])
overview = OverviewCardBlock([OverviewCardItem("sg", Text("text","新加坡"), MetricIndicatorInline("78 ms"))])
contexts = ContextCardBlock([ContextCardItem("api","API","运行中"),ContextCardItem("job","任务队列","空闲")],"grid",true,@ToAssistant("解释选中的服务"))
visuals = VisualCardBlock([VisualCardItem(BoldText("text","新版本"),"release","cover",Tag("已发布"))])
```

## 明细、列表与组合卡片

```openui
root = Stack([summary, events, products, region])
summary = EntityList([{left:"成功",right:"42"},{left:"失败",right:"0"}],"default",{left:"状态",right:"请求数"})
events = ListBlock([ListItem("已接收","10:00"),ListItem("已处理","10:01")],"number")
products = CompositeCardBlock([CompositeCardItem("standard",ImageText("logo","图标","标准套餐"),[TextContent("按月计费")],{price:MetricIndicatorWithStrikethrough("¥80",null,"¥100"),button:choose})])
choose = Button("查看套餐",@ToAssistant("请解释标准套餐"))
region = ImageTextLarge("map","地图","服务区域","亚太")
```

## 排序后按行编辑

点击**反转顺序**，再编辑首行的 13 号工单。保存后，表格和下方的文字会一起更新。再次反转可以看到修改仍属于 13 号工单。

```openui
root = Stack([heading, sort, tickets, editor, status])
heading = CardHeader("工单", "按编号排序后，仍可编辑对应行")
sort = Button("反转顺序", @Set($order, $order == "asc" ? "desc" : "asc"), "secondary")
tickets = Table([
  Col("编号", rows.id, "number"),
  Col("标题", rows.title),
  Col("操作", @Each(rows, "ticket", Button("编辑", Action([
    @Set($id, ticket.id),
    @Set($draft, ticket.title),
    @Set($open, true)
  ]), "secondary")), "action")
])
rows = @Sort($tickets, "id", $order)
editor = Modal("修改工单 " + $id, $open, [details])
details = Form("edit", Buttons([save]), [
  FormControl("标题",Input("title","输入标题","text",{required:true},$draft))
])
save = Button("保存", Action([
  @Set($tickets, @Each($tickets, "t", t.id == $id ? {id:t.id,title:$draft} : t)),
  @Set($open, false),
  @Set($status, "已保存 " + $id + " · " + $draft)
]))
status = TextContent($status,"small")
$tickets = [{id:11,title:"服务升级"},{id:12,title:"发布检查"},{id:13,title:"版本说明"}]
$order = "asc"
$id = 0
$draft = ""
$open = false
$status = "所有更改仅保留在本次预览中"
```

## 查询和修改待办

内置示例的宿主用内存列表响应四个指定请求。添加、修改或移除成功后，程序重新查询列表，再清空输入框或关闭编辑卡片。试着添加同名事项，失败时输入内容会保留。切换示例或点击 **Replay** 会重置列表。通过文件路径打开时仅展示程序，不提供这些请求的响应。

```openui
root = Stack([heading, compose, feedback, board, editor])
heading = CardHeader("团队待办", "本地示例 · 最多 6 项")
compose = Form("newTask", Buttons([create]), [
  FormControl("事项",Input("title","输入新事项","text",{required:true,maxLength:40},$title))
])
create = Button("添加",Action([@Run(add),@Run(tasks),@Reset($title)]))
feedback = add.status == "error" ? TextCallout("danger","添加失败",add.error) : null
tasks = Query("demo_tasks", {}, {rows:[]})
board = Table([
  Col("事项",tasks.rows.title),
  Col("状态",@Each(tasks.rows,"r",Tag(r.stage == "done" ? "已完成" : "待处理",null,"sm",r.stage == "done" ? "success" : "info"))),
  Col("操作",@Each(tasks.rows,"r",Button("编辑",Action([
    @Set($id,r.id), @Set($draft,r.title), @Set($stage,r.stage), @Set($open,true)
  ]),"secondary")))
])
editor = Modal("编辑待办",$open,[details,issue])
details = Form("edit",Buttons([save,erase]),[
  FormControl("名称",Input("draft","","text",{required:true,maxLength:40},$draft)),
  FormControl("状态",Select("stage",[SelectItem("todo","待处理"),SelectItem("done","已完成")],null,null,$stage))
])
save = Button("保存",Action([@Run(change),@Run(tasks),@Set($open,false)]))
erase = Button("移除",Action([@Run(drop),@Run(tasks),@Set($open,false)]),"secondary","destructive")
issue = change.status == "error" ? TextCallout("danger","保存失败",change.error) : null
add = Mutation("demo_add",{title:$title})
change = Mutation("demo_change",{id:$id,title:$draft,stage:$stage})
drop = Mutation("demo_drop",{id:$id})
$title = ""
$id = ""
$draft = ""
$stage = "todo"
$open = false
```

## 节点巡检

接收时可以看到折线图的区域均值逐点增加。接收完成后，点**下一站**切到东京，观察延迟告警和各服务的错误率。点**分析此站**可以在窗口底部预览提问。示例只使用本地数据。

```openui
root = Stack([heading,summary,trend,services,nav])
$index = 0
sites = [
  {id:"SIN",name:"新加坡",flag:"🇸🇬",ms:[39,45,42,64,58,43,51,46],rps:[912,387,245],errors:[0.02,0.06,0.01]},
  {id:"NRT",name:"东京",flag:"🇯🇵",ms:[48,44,52,59,67,115,146,132],rps:[810,525,318],errors:[0.07,2.81,0.04]},
  {id:"SYD",name:"悉尼",flag:"🇦🇺",ms:[73,78,72,66,85,81,65,60],rps:[711,320,168],errors:[0.01,0.03,0.02]}
]
site = sites[$index]
latest = site.ms[site.ms.length - 1]
heading = Stack([CardHeader("节点巡检","亚太区 · 最近 8 小时"),Tag(($index+1) + " / " + sites.length,null,"sm","info")],"row","s","center","between")
summary = Card([Stack([InlineHeader(site.flag + " " + site.name + " · " + site.id, "P95 延迟  " + latest + " ms"),health],"row","s","center","between")])
health = latest > 100 ? Tag("延迟偏高",null,"md","danger") : Tag("正常",null,"md","success")
trend = LineChart(["09:00","10:00","11:00","12:00","13:00","14:00","15:00","16:00"],[
  Series(site.name,site.ms),
  Series("区域均值",[
    53,
    56,
    55,
    63,
    70,
    80,
    87,
    79
  ])
],"linear",null,"ms",180)
services = Table([
  Col("服务",["API 网关","全文检索","订单"]),
  Col("请求 / 秒",site.rps,"number"),
  Col("错误率",@Each(site.errors,"e",e + "%"))
])
nav = Buttons([previous,next,ask])
previous = Button("上一站",@Set($index,($index+sites.length-1)%sites.length),"secondary")
next = Button("下一站",@Set($index,($index+1)%sites.length),"secondary")
ask = Button("分析此站",@ToAssistant("请分析" + site.name + "节点的延迟和错误率",{region:site.id,p95:latest,errors:site.errors}))
```

## 区域延迟地图

第 15 页使用 Native 组件库的 `Chart`。四条模拟读数逐条到达，地图和表格一起更新。圆点落在 gCharts 内置 `world` 地图的区域中心，仅代表区域汇总。蓝点低于 100 毫秒，红点达到告警阈值。接收完成后可用滚轮缩放、拖动平移，或用键盘切换 **仅告警** 和 **看全球**。**分析** 只预览当前筛选结果。

```openui-native
root = Stack([summary,world,tools,details])
$near = true
$alerts = false
flagged = @Filter(readings,"value",">=",100)
shown = $alerts ? flagged : readings
summary = Row([title,count])
title = Label("区域 P95 延迟 (ms)")
count = Badge(shown.length + " 个区域", $alerts ? "red" : "blue")
world = Chart({
  animation:false,
  geo:{map:"world",center:$near ? "Singapore" : null,zoom:$near ? 1.65 : 1,aspectScale:1,roam:true,
    itemStyle:{areaColor:"#dbe6f2",borderColor:"#ffffff",borderWidth:0.8}},
  series:[{type:"effectScatter",coordinateSystem:"geo",name:"P95 (ms)",symbolSize:11,
    label:{show:$near,color:"#163154",fontSize:12},labelLayout:{hideOverlap:true},
    data:@Each(shown,"r",{name:r.name,value:r.value,labelText:r.place + " " + r.value,
      itemStyle:{color:r.value >= 100 ? "#be123c" : "#1d4ed8"}})}]
})
tools = Row([filter,scale,ask])
filter = Checkbox("仅告警",$alerts)
scale = Button($near ? "看全球" : "看亚太",@Set($near,!$near))
ask = Button("分析",@ToAssistant("分析这 " + shown.length + " 个区域的 P95 延迟",{metrics:shown}))
details = Table(["区域","P95 延迟"],@Each(shown,"r",[r.flag + " " + r.place,r.value + " ms"]))
readings = [
    {name:"Singapore",place:"新加坡",flag:"🇸🇬",value:46},
    {name:"Japan",place:"日本",flag:"🇯🇵",value:132},
    {name:"Australia",place:"澳大利亚",flag:"🇦🇺",value:57},
    {name:"India",place:"印度",flag:"🇮🇳",value:108}
]
```

## 分区发布进度

第 16 页在 ReactUI 会话中注册 `Chart`、`Progress`、`Badge` 和 `Checkbox`。四条模拟发布记录依次到达，地图、进度条和柱状图同步更新。勾选 **仅未完成** 可筛选记录，点击 **看明细** 可切换到 ReactUI 表格。**汇报** 只在本地预览当前筛选结果。

```openui
root = Stack([header,progress,regions,tools,result])
$pending = false
$details = false
incomplete = @Filter(sites,"value","<",100)
shown = $pending ? incomplete : sites
average = @Round(@Avg(shown.value))
header = Stack([title,status],"row","s","center","between")
title = TextContent("分区发布进度","large-heavy")
status = Badge(shown.length + " 个区域",$pending ? "yellow" : "blue")
progress = Progress(average,"平均进度 " + average + "%")
regions = Chart({
  animation:false,
  geo:{map:"china",roam:true,itemStyle:{areaColor:"#dbe6f2",borderColor:"#ffffff",borderWidth:1}},
  series:[{type:"effectScatter",coordinateSystem:"geo",name:"发布进度 (%)",symbolSize:11,
    label:{show:true,color:"#163154",fontSize:12},labelLayout:{hideOverlap:true},
    data:@Each(shown,"s",{name:s.name,value:s.value,labelText:s.name + " " + s.value + "%",
      itemStyle:{color:s.value == 100 ? "#047857" : "#1d4ed8"}})}]
})
tools = Stack([filter,view,send],"row","s","center")
filter = Checkbox("仅未完成",$pending)
view = Button($details ? "看图表" : "看明细",@Set($details,!$details),"secondary")
send = Button("汇报",@ToAssistant("汇报 " + shown.length + " 个区域的发布进度，平均 " + average + "%",{sites:shown}))
result = $details ? table : bars
table = Table([Col("区域",shown.name),Col("进度",@Each(shown,"s",s.value + "%"))])
bars = BarChart(shown.name,[Series("进度",shown.value)],"grouped",null,"%",152)
sites = [
    {name:"四川",value:64},
    {name:"北京",value:100},
    {name:"广东",value:80},
    {name:"上海",value:100}
]
```

## 发布流程与依赖

第 17 页用三个标签展示一次模拟发布。流程图、服务依赖图和巡检结果分别由 Mermaid、Graphviz DOT 和 Infographic 描述。第一条连线到达后即可暂停预览。继续播放时，后续连线与巡检结果会依次补入，当前标签保持选中。

```openui
root = Stack([heading,views,note])
heading = Stack([CardHeader("服务发布","生产环境 · v2.4"),Badge("已上线","green")],"row","s","center","between")
views = Tabs([TabItem("steps","发布流程",[flow]),TabItem("links","服务依赖",[links]),TabItem("checks","巡检结果",[checks])])
flow = Mermaid("flowchart TD\nA[构建服务] --> B{测试}\nB -->|通过| C[发布]\nB -->|失败| D[修复]")
links = Graphviz("digraph Services { rankdir=LR;\nGateway -> API;\nAPI -> Cache;\nAPI -> Database;\nWorker -> Database;\n}")
checks = Infographic("infographic list-grid-badge-card\ndata\n  items\n    - label 接口测试\n      value 120\n    - label 回归测试\n      value 52\n    - label 冒烟测试\n      value 12\n    - label 性能测试\n      value 8")
note = TextContent("共通过 192 项检查。发布后继续观察接口延迟。")
```

## 逐站生成趋势图

第 18 页逐条接收八个站点的模拟记录。每条记录会增加一个站点标签和一行汇总。窄屏下可用标签栏两端的箭头翻页，聚焦标签栏后按 End 可直接选中 **孟买**。点击 **延迟优先**，孟买会从末项排到第一项，当前曲线保持可见。点击 **原始顺序** 可恢复接收顺序。

```openui
root = Stack([heading,views,table])
$ranked = false
heading = Stack([CardHeader("站点延迟","最近 20 分钟"),sort],"row","s","center","between")
sort = Button($ranked ? "原始顺序" : "延迟优先",@Set($ranked,$ranked == false),"secondary")
times = ["09:00","09:05","09:10","09:15","09:20"]
shown = $ranked ? @Sort(sites,"latest","desc") : sites
views = Tabs(@Each(shown,"s",TabItem(s.id,s.flag + " " + s.name,[
  Stack([TextContent(s.name + "  " + s.latest + " ms","large-heavy"),Tag(s.latest > 80 ? "需复查" : "正常",null,"sm",s.latest > 80 ? "warning" : "success")],"row","s","center","between"),
  LineChart(times,[Series("延迟",s.history)],"linear",null,"ms",184),
  TextContent(s.note)
])))
table = Table([Col("站点",@Each(shown,"s",s.flag + " " + s.name)),Col("当前",@Each(shown,"s",s.latest + " ms")),Col("峰值",@Each(shown,"s",@Max(s.history) + " ms"))])
sites = [
    {id:"sg",name:"新加坡",flag:"🇸🇬",history:[46,51,43,39,42],latest:42,note:"最近三次读数均低于 45 ms。"},
    {id:"jp",name:"东京",flag:"🇯🇵",history:[56,64,75,71,68],latest:68,note:"09:10 达到峰值，随后连续两次下降。"},
    {id:"kr",name:"首尔",flag:"🇰🇷",history:[58,66,84,112,105],latest:105,note:"连续三次超过 80 ms，建议复查链路。"},
    {id:"bkk",name:"曼谷",flag:"🇹🇭",history:[46,52,49,56,54],latest:54,note:"五次读数均低于 60 ms。"},
    {id:"kul",name:"吉隆坡",flag:"🇲🇾",history:[32,36,31,29,28],latest:28,note:"当前读数为本时段最低值。"},
    {id:"jkt",name:"雅加达",flag:"🇮🇩",history:[77,86,91,76,69],latest:69,note:"09:15 起降至 80 ms 以内。"},
    {id:"syd",name:"悉尼",flag:"🇦🇺",history:[71,64,69,74,73],latest:73,note:"本时段最高读数为 74 ms。"},
    {id:"bom",name:"孟买",flag:"🇮🇳",history:[72,83,106,128,118],latest:118,note:"当前比 80 ms 的目标高出 38 ms。"}
]
```
