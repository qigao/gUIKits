# 亚太站点巡检

本轮模拟检测覆盖四个站点，目标延迟为 **80 ms 以内**。

```openui
root = Stack([summary,views,sites])
views = Tabs([TabItem("latency","延迟对比",[chart]),TabItem("followup","复查流程",[flow])])
flow = Mermaid("flowchart TD\nA[复测站点] --> B{超过 80 ms?}\nB -->|是| C[检查链路]\nB -->|否| D[记录结果]")
summary = Stack([progress,status],"row","s","center","between")
progress = Progress(samples.length * 25,"已检测 " + samples.length + " / 4")
slow = @Filter(samples,"ms",">",80)
status = Badge(slow.length == 0 ? "已测达标" : slow.length + " 个超标",slow.length == 0 ? "green" : "yellow")
chart = BarChart(samples.city,[Series("延迟",samples.ms)],"grouped",null,"ms",156)
sites = Table([Col("站点",@Each(samples,"s",s.flag + " " + s.city)),Col("延迟",@Each(samples,"s",s.ms + " ms")),Col("状态",@Each(samples,"s",s.ms > 80 ? "需复查" : "正常"))])
samples = [
    {city:"新加坡",flag:"🇸🇬",ms:42},
    {city:"东京",flag:"🇯🇵",ms:68},
    {city:"首尔",flag:"🇰🇷",ms:105},
    {city:"悉尼",flag:"🇦🇺",ms:73}
]
```

**建议**　复测首尔，延迟高出 25 ms。
