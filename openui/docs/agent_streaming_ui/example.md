# 发布检查 🚀

正在检查新版本的接口和后台任务。

```guikits
{
  "v": 1,
  "type": "card",
  "title": "部署状态",
  "children": [
    {"type":"label","id":"region","text":"新加坡 🇸🇬"},
    {"type":"progress","id":"deploy","label":"部署进度","value":10},
    {"type":"badge","id":"status","text":"检查中","color":"blue"}
  ]
}
```

## 接口耗时

```guikits
{
  "type": "table",
  "id": "results",
  "columns": ["时间", "接口", "耗时"],
  "rows": [
    ["10:01", "/users", "32 ms"],
    ["10:02", "/orders", "48 ms"]
  ]
}
```

```guikits
{"id":"deploy","op":"update","value":65}
```

```guikits
{"id":"results","op":"append","rows":[["10:03","/products","21 ms"]]}
```

```gcharts
{"xAxis":{"type":"category","data":["users","orders","products"]},"yAxis":{"type":"value"},"series":[{"type":"bar","data":[32,48,21]}]}
```

## 检查记录

```guikits
{"type":"list","id":"checks","items":[{"key":"api","text":"接口检查通过"}]}
```

```guikits
{"id":"checks","op":"append","items":[{"key":"worker","text":"后台任务检查通过 👩🏽‍💻"}]}
```

```guikits
{"type":"tree","id":"services","items":[{"key":"app","text":"应用","children":[{"key":"api","text":"API"}]}]}
```

```guikits
{"id":"services","op":"append","items":[{"key":"jobs","text":"后台任务"}]}
```

```guikits
{"id":"deploy","op":"update","value":100}
```

```guikits
{"id":"status","op":"update","text":"已完成","color":"green"}
```

全部检查通过。
