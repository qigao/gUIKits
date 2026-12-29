# 筛选运行记录

选择要查看的服务和记录范围。备注只保留在本地。

```guikits
{
  "v": 2,
  "type": "form",
  "id": "filter",
  "title": "运行记录",
  "submit": "查看筛选条件",
  "children": [
    {"type":"input","id":"query","label":"关键词","placeholder":"例如 timeout"},
    {"type":"select","id":"service","label":"服务","options":[
      {"key":"api","text":"API 服务"},
      {"key":"worker","text":"后台任务"}
    ],"value":"api"},
    {"type":"checkbox","id":"failed","label":"只显示失败记录","checked":true},
    {"type":"input","id":"memo","label":"本地备注"}
  ]
}
```

```guikits
{"v":2,"type":"button","id":"refresh","text":"请求刷新"}
```
