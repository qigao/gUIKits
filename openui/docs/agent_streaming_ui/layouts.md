# 发布看板

```guikits
{
  "v": 1,
  "id": "release",
  "type": "tabs",
  "children": [
    {
      "key": "summary",
      "title": "概览",
      "content": {
        "type": "column",
        "children": [
          {"type":"row","id":"heading","children":[
            {"type":"label","id":"service","text":"API 服务"},
            {"type":"badge","id":"status","text":"部署中","color":"blue"}
          ]},
          {"type":"grid","id":"metrics","columns":2,"children":[
            {"type":"card","id":"build","title":"构建","children":[
              {"type":"progress","id":"compile","value":100}
            ]},
            {"type":"card","id":"publish","title":"发布","children":[
              {"type":"progress","id":"deploy","value":25}
            ]},
            {"type":"label","id":"region","text":"新加坡 🇸🇬"}
          ]}
        ]
      }
    },
    {
      "key": "details",
      "title": "详情",
      "content": {
        "type": "accordion",
        "id": "details",
        "children": [
          {"key":"checks","title":"检查结果","content":{
            "type":"table","id":"results","columns":["步骤","结果"],"rows":[["构建","通过"]]
          }},
          {"key":"notes","title":"发布说明","content":{
            "type":"label","id":"note","text":"等待发布"
          }}
        ]
      }
    }
  ]
}
```

```guikits
{"op":"update","id":"deploy","value":100}
```

```guikits
{"op":"append","id":"results","rows":[["发布","通过"]]}
```

```guikits
{"op":"update","id":"note","text":"所有节点已更新"}
```

```guikits
{"op":"update","id":"status","text":"已完成","color":"green"}
```
