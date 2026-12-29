// Optional reference run. Only this test needs JavaScript or React.
import { createRequire } from "node:module";
import { readFileSync } from "node:fs";
import { resolve } from "node:path";
import { pathToFileURL } from "node:url";
import { execFileSync } from "node:child_process";
import assert from "node:assert/strict";

const [, , binary, prefix = "."] = process.argv;
assert(binary, "Pass the path to the openui_library_test executable");
process.env.OPENUI_TELEMETRY_DISABLED = "1";
const require = createRequire(resolve(prefix, "package.json"));
const { createParser, createStreamingParser } = require("@openuidev/lang-core");
const { createRendererRuntime } = require("@openuidev/lang-core/runtime");
const { openuiLibrary } = require("@openuidev/react-ui/genui-lib");
const native = (op, input = "") => execFileSync(binary, [op], { input, encoding: "utf8" });
const schema = JSON.parse(native("--schema"));
const prompt = native("--prompt");
const upstream = openuiLibrary.toJSONSchema();
const names = Object.keys(schema.properties);
assert.deepEqual([...names].sort(), Object.keys(upstream.properties).sort());

for (const name of names) {
  assert(prompt.includes(name + "("), name);
  const actual = schema.$defs[name];
  const reference = upstream.$defs[name];
  assert(reference, name);
  assert.deepEqual(Object.keys(actual.properties), Object.keys(reference.properties), name);
  assert.deepEqual(actual.required ?? [], reference.required ?? [], name);
  for (const [key, attr] of Object.entries(actual.properties)) {
    assert.deepEqual(attr.type, reference.properties[key].type, name + "." + key);
    assert.deepEqual(attr.default, reference.properties[key].default, name + "." + key);
    const choices = reference.properties[key].enum;
    if (choices) assert.deepEqual(attr.enum, choices.filter(x => name !== "Input" || x !== "password"), name + "." + key);
  }
}
console.log("Matched argument order, top-level types, defaults and required fields for", names.length, "openuiLibrary signatures");

// Compare the visible component tree while the assignment is still open.
// The native session keeps actions inert until the transport is sealed.
const inline = ['root = Stack([CardHeader("Sum', 'mary"),', ' TextContent("Liv', 'e 👩🏽‍💻"),',
  '\nCard([Label("A"), ', 'Button("Review"),', 'Label("B")])',
  ', LineChart(["1","2"],[Series("Q",[1,2])])', '])'];
const fragments = ['root = Stack([heading,details])\nheading = TextContent("状', '态 🇸🇬',
  '")\ndetails = Card([Label("内', '容"), Label("two")', '])'];
const longText = ['root = Stack([CardHeader("Report"),TextContent("', "数据📊".repeat(500),
  "🇸🇬 ".repeat(640), 'end"), MarkDownRenderer("### Report', "\\n\\n**正文** 👩🏽‍💻".repeat(212), '")])'];
let previews = 0;
for (const chunks of [inline, fragments, longText]) {
  const stream = createStreamingParser(upstream, "Stack");
  function visible(node) {
    const { typeName, props } = node;
    const tree = [typeName];
    if (["CardHeader", "TextContent", "Label", "Button"].includes(typeName))
      tree.push(props.text ?? props.title ?? props.label);
    if (typeName === "MarkDownRenderer") tree.push(props.textMarkdown);
    return tree.concat((props.children || []).filter(x => x?.typeName).map(visible));
  }
  let text = "";
  const expected = chunks.map(chunk => visible(stream.set(text += chunk).root));
  assert.deepEqual(JSON.parse(native("--stream", JSON.stringify(chunks))), expected);
  previews += chunks.length;
}
console.log("Matched", previews, "streaming component previews before finish");

// Compare delimited points while the chart/table expression is still open.
// The native radar renderer reserves one slot for every axis.
const inlineData = [
  ...["LineChart","AreaChart","BarChart","HorizontalBarChart","RadarChart"].map(name => [
    name + '(["A","B","C"], [Series("Current",[2,', 'null,', '3]), Series("Prior",[1,', '4,', '2])])'
  ]),
  ...["PieChart","RadialChart","SingleStackedBarChart"].map(name =>
    [name + '(["A","B","C"], [2,', '3,', '4])']),
  ['ScatterChart([ScatterSeries("A",[Point(1,2),', 'Point(2,3,4),', 'Point(3,5)])])'],
  ['Table([Col("City",["东京",', '"新加坡🇸🇬"]),', 'Col("Total",[123,', '456],"number")])']
];
const inlineExpected = [];
for (const chunks of inlineData) {
  chunks[0] = "root = Stack([plot])\nplot = " + chunks[0];
  const stream = createStreamingParser(upstream,"Stack");
  let text = "";
  for (const chunk of chunks) {
    const page = stream.set(text += chunk);
    assert.deepEqual(page.meta.errors, []);
    const {typeName, props: p} = page.root.props.children[0];
    if (typeName === "Table") {
      const columns = p.columns.map(c => c.props.data);
      inlineExpected.push(columns[0].map((_, i) => columns.map(c => String(c[i] ?? ""))));
    } else if (typeName === "ScatterChart") {
      inlineExpected.push(p.datasets.map(ds => ds.props.points.map(({props: {x,y,z}}) =>
        z === undefined ? [x,y] : [x,y,z])));
    } else if (p.series) {
      inlineExpected.push(p.series.map(({props: {values}}) => typeName === "RadarChart"
        ? p.labels.map((_, i) => values[i] ?? null) : values));
    } else inlineExpected.push(p.values);
  }
}
assert.deepEqual(JSON.parse(native("--inline-data", JSON.stringify(inlineData))), inlineExpected);
console.log("Matched", inlineExpected.length, "inline array previews across nine charts and Table");

const collections = [
  ['Select("pick",[SelectItem("a","Alpha")', ',SelectItem("b","Beta")', '])'],
  ['RadioGroup("pick",[RadioItem("Alpha","SG","a")', ',RadioItem("Beta","JP","b")', '],"b")'],
  ['CheckBoxGroup("pick",[CheckBoxItem("Alpha","SG","a")', ',CheckBoxItem("Beta","JP","b")', '])'],
  ['SwitchGroup("pick",[SwitchItem("Alpha",null,"a")', ',SwitchItem("Beta",null,"b")', '])'],
  ['Chips("pick",null,[ChipItem("a","新加坡 🇸🇬")', ',ChipItem("b","日本 🇯🇵")', '],null,["b"])'],
  ['OptionCards("pick",null,[OptionCard("a","Alpha")', ',OptionCard("b","Beta")', '],null,"b")'],
  ['Steps([StepsItem("Arrive","One")', ',StepsItem("Leave","Two")', '])'],
  ['TagBlock(["工程",', '"运营",', '"财务"])'],
  ['EntityList([{left:"SG",right:"1"},', '{left:"JP",right:"2"}])'],
  ['ImageGallery([{src:"a",alt:"Before"},', '{src:"b",alt:"After"}])'],
  ['ListBlock([ListItem("Rain","1 mm")', ',ListItem("Snow","2 mm")', '])'],
  ['ContextCardBlock([ContextCardItem("a","SG","1")', ',ContextCardItem("b","JP","2")', '])'],
  ...["Tabs", "Accordion"].map(name => {
    const item = name === "Tabs" ? "TabItem" : "AccordionItem";
    return [name + '([' + item + '("a","SG",[Label("S', 'G")])', ',' + item + '("b","JP",[Label("JP")])', '])'];
  }),
  ...["Tabs", "Accordion"].map(name => {
    const item = name === "Tabs" ? "TabItem" : "AccordionItem";
    return [name + '([early,late])\n', 'late = ' + item + '("b","Second",[Label("Pa', 'rtial")])\n',
      'early = ' + item + '("a","First",[summary])\n', 'summary = Label("Ready")\n'];
  }),
  ['Carousel([[TextContent("Pa', 'ge 1")]', ',[TextContent("Page 2")]', '])']
];
const collectionExpected = [];
const panelValues = items => items.map(({props}) =>
  [props.value, props.trigger, props.content.map(child => child.props.text)]);
for (const chunks of collections) {
  chunks[0] = "root = Stack([feed])\nfeed = " + chunks[0];
  const stream = createStreamingParser(upstream, "Stack");
  let text = "";
  for (const chunk of chunks) {
    const page = stream.set(text += chunk);
    assert.deepEqual(page.meta.errors, [], text);
    const {typeName, props: p} = page.root.props.children[0];
    if (typeName === "TagBlock") collectionExpected.push(p.tags);
    else if (typeName === "ImageGallery") collectionExpected.push(p.images.map(item => item.alt));
    else if (typeName === "EntityList") collectionExpected.push(p.rows.map(item => item.left));
    else if (typeName === "Carousel") collectionExpected.push(p.children.map((page, i) =>
      [`page${i+1}`, `${i+1} / ${p.children.length}`, page.map(child => child.props.text)]));
    else if (typeName === "Tabs" || typeName === "Accordion") collectionExpected.push(panelValues(p.items));
    else collectionExpected.push(p.items.map(({ props }, i) => typeName === "Steps"
      ? (i + 1) + ". " + props.title + "  " + props.details : props.label ?? props.trigger ?? props.title));
  }
}
// @Each needs the renderer's row scope as well as the streaming parser.
for (const [type, item] of [["Tabs","TabItem"],["Accordion","AccordionItem"]]) {
  const chunks = ['root = Stack([feed])\nfeed = ' + type + '(@Each(rows,"r",' + item +
    '(r.id,r.city,[Label(r.city),Label(r.status)])))\nrows = [{id:"sg",city:"新加坡",status:"OK"},',
    '{id:"jp",city:"东京",status:"OK"},', '{id:"kr",city:"首尔",status:"Check"}]'];
  const runtime = createRendererRuntime({
    library: openuiLibrary, callbacks: () => ({onError: errors => assert.deepEqual(errors, [])})
  });
  runtime.mount();
  try {
    let input = "";
    for (const [i, chunk] of chunks.entries()) {
      const {tree} = runtime.render(input += chunk, i + 1 < chunks.length);
      const values = panelValues(tree.root.props.children[0].props.items);
      assert.equal(values.length, i + 1);
      collectionExpected.push(values);
    }
    collections.push(chunks);
  } finally {
    runtime.unmount();
  }
}
assert.deepEqual(JSON.parse(native("--collections", JSON.stringify(collections))), collectionExpected);
console.log("Matched", collectionExpected.length, "streaming choices, lists, panels and collection previews");

const source = readFileSync(new URL("../docs/agent_streaming_ui/analytics.openui", import.meta.url), "utf8");
for (const catalog of [schema, upstream]) {
  const parsed = createParser(catalog, "Stack").parse(source);
  assert.deepEqual(parsed.meta.errors, []);
  const stream = createStreamingParser(catalog, "Stack");
  for (let i = 1; i < source.length; i += 5) stream.set(source.slice(0, i));
  const complete = stream.set(source, true);
  assert.deepEqual(complete.meta.errors, []);
  assert.deepEqual(complete.root, parsed.root);
}

function referenceReport(search, order, program = source, streaming = false) {
  const errors = [];
  const rt = createRendererRuntime({
    library: openuiLibrary,
    initialState: () => ({ $search: search, $order: order }),
    callbacks: () => ({ onError: list => errors.push(...list) })
  });
  rt.mount();
  try {
    rt.render(program, streaming);
    rt.commit();
    const { tree } = rt.render(program, streaming);
    assert.deepEqual(errors, []);
    const [, , metrics, plot, results] = tree.root.props.children;
    const [total, average] = metrics.props.children.map(card => card.props.children[1].props.text);
    const out = { total, average, labels: plot.props.labels, values: plot.props.series[0].props.values,
                  columns: [], rows: [] };
    if (results.typeName === "Table") {
      const cols = results.props.columns.map(col => col.props);
      out.columns = cols.map(col => col.label);
      out.rows = cols[0].data.map((_, i) => cols.map(col => String(col.data[i])));
    } else out.empty = results.props.text;
    return out;
  } finally {
    rt.unmount();
  }
}

const samples = source.indexOf("samples = [");
assert(samples > 0);
const records = [];
const frames = [];
let start = 0;
for (const match of source.slice(samples).matchAll(/}(?:,|])/g)) {
  const end = samples + match.index + match[0].length;
  records.push(source.slice(start, end));
  frames.push(referenceReport("", "time", source.slice(0, end), true));
  start = end;
}
assert.equal(records.length, 6);
assert.deepEqual(JSON.parse(native("--rows", JSON.stringify(records))), frames);
console.log("Matched", records.length, "live chart, table and metric updates at record boundaries");

let scenarios = 0;
for (const search of ["", "api", "work", "API", "👩🏽‍💻"]) {
  for (const order of ["time", "ms"]) {
    const expected = referenceReport(search, order);
    const actual = JSON.parse(native("--compare", JSON.stringify({ source, search, order })));
    assert.deepEqual(actual, expected, JSON.stringify({ search, order }));
    ++scenarios;
  }
}
console.log("Matched metrics, chart axes, values, headers, cells and empty state for", scenarios, "report states");

const invalid = [
  'root = Stack([Label("OK"),Missing("test"),TextContent("After")])',
  'root = Stack([Label("OK","X"),TextContent("After","oops")])',
  'root = Stack([Label(2),Label(null),Label(),TextContent("After")])',
  'root = Stack([Label(@Mystery() || "OK"),TextContent("After")])',
  'root = Stack([Query("test",{}),Label("OK")])',
  'root = Stack([a,b])\na = TextContent("Hello")\nb = Label(null)',
  'page = Stack([Label("OK")])',
];
const parser = createParser(upstream, "Stack");
for (const input of invalid) {
  const result = parser.parse(input);
  const issues = result.meta.errors.map(e => [e.code, e.component, e.path, e.statementId, e.severity === "warning"]);
  const rt = createRendererRuntime({ library: openuiLibrary, callbacks: () => ({ onError: () => {} }) });
  rt.mount();
  try {
    const { tree } = rt.render(input, false);
    const labels = tree.root.props.children.map(child => child.props.text);
    assert.deepEqual(JSON.parse(native("--issues", input)), { issues, labels }, input);
  } finally {
    rt.unmount();
  }
}
console.log("Matched diagnostic codes, locations, severity and surviving labels for", invalid.length, "programs");

const docs = readFileSync(new URL("../docs/agent_streaming_ui/openui_gallery.md", import.meta.url), "utf8");
const programs = JSON.parse(native("--gallery", docs));
const dashboard = programs.find(page => page.includes("regions = Chart("));
assert.ok(dashboard);
const diagrams = programs.find(page => page.includes("flow = Mermaid("));
assert.ok(diagrams);
const examples = programs.filter(page => page !== dashboard && page !== diagrams);
const used = new Set();
const exported = createParser(schema, "Stack");
for (const example of examples) {
  for (const match of example.matchAll(/\b([A-Z]\w*)\(/g)) if (names.includes(match[1])) used.add(match[1]);
  for (const reader of [parser, exported]) {
    const page = reader.parse(example);
    assert.deepEqual(page.meta.errors, [], example);
    assert.equal(page.root?.typeName, "Stack");
  }
}
assert.deepEqual(names.filter(name => !used.has(name)), []);
console.log("Mounted and parsed", examples.length, "gallery programs covering", used.size, "components");

// Read the same Markdown as the desktop preview. The C++ document parser
// supplies the actual top-level fence body and the display-only manifest.
const documentText = readFileSync(new URL("../docs/agent_streaming_ui/streaming.md", import.meta.url), "utf8");
const document = JSON.parse(native("--document", documentText));
const display = JSON.parse(document.schema);
const displayParser = createParser(display, "Stack");
assert.deepEqual(displayParser.parse(document.source).meta.errors, []);
assert.equal(display.properties.Button, undefined);
assert.equal(display.properties.Checkbox, undefined);
const card = displayParser.parse('root = Stack([OverviewCardBlock([],"grid",true,null,"s")])');
assert.deepEqual(card.meta.errors, []);
assert.equal(card.root.props.children[0].props.gap, "s");
const displayFrames = [];
const displayRuntime = createRendererRuntime({
  library: {...openuiLibrary, root: "Stack", toJSONSchema: () => display},
  callbacks: () => ({ onError: errors => assert.deepEqual(errors, []) })
});
displayRuntime.mount();
try {
  const capture = (input, partial) => {
    const {tree} = displayRuntime.render(input, partial);
    const [summary, views, table] = tree.root.props.children;
    const panels = views.props.items.map(item => [item.props.value, item.props.trigger]);
    const [chart, flow] = views.props.items.map(item => item.props.content[0]);
    assert.equal(chart.typeName, "BarChart");
    assert.equal(flow.typeName, "Mermaid");
    const [progress,status] = summary.props.children;
    const columns = table.props.columns.map(col => col.props.data);
    displayFrames.push({panels, flow: flow.props.source, progress: progress.props.value, status: status.props.text,
      labels: chart.props.labels, values: chart.props.series[0].props.values,
      rows: columns[0].map((_, i) => columns.map(col => col[i]))});
  };
  for (const row of document.source.matchAll(/^    \{city:.*\},\r?$/gm))
    capture(document.source.slice(0,row.index + row[0].length), true);
  capture(document.source,false);
} finally {
  displayRuntime.unmount();
}
assert.deepEqual(displayFrames.map(f => f.progress), [25,50,75,100]);
assert.deepEqual(document.frames, JSON.parse(JSON.stringify(displayFrames)));
console.log("Matched", displayFrames.length, "fenced Markdown frames and display-only argument positions");

// Extend the parser used by the reference renderer with exactly the same
// host-selected signatures as the desktop gallery. JS never draws the map.
const extended = JSON.parse(native("--extended-schema"));
const system = native("--extended-prompt");
const extra = Object.keys(extended.properties).filter(name => !names.includes(name));
assert.deepEqual(extra.sort(), ["Badge","Chart","Checkbox","Graphviz","Infographic","Mermaid","Progress"]);
for (const name of extra) assert(system.includes(name + "("));
assert(system.includes("type before data and series before dataset"));
for (const name of names) {
  assert.deepEqual(extended.properties[name], schema.properties[name]);
  if (name !== "FormControl") assert.deepEqual(extended.$defs[name], schema.$defs[name]);
}
assert(extended.$defs.FormControl.properties.input.anyOf.some(x => x.$ref === "#/$defs/Checkbox"));
const extendedParser = createParser(extended, "Stack");
const extendedLibrary = { ...openuiLibrary, root: "Stack", toJSONSchema: () => extended };
assert.deepEqual(extendedParser.parse(dashboard).meta.errors, []);
assert.deepEqual(extendedParser.parse(diagrams).meta.errors, []);
for (const name of ["Mermaid", "Graphviz", "Infographic"]) {
  const input = `root = Stack([${name}("A\\nB")])`;
  for (const reader of [displayParser, extendedParser]) {
    const page = reader.parse(input);
    assert.deepEqual(page.meta.errors, []);
    assert.equal(page.root.props.children[0].props.source, "A\nB");
  }
}
console.log("Matched all three diagram signatures in display and interactive programs");
const badExtensions = [
  'root = Stack([Label("OK"),Chart(1),Progress("bad"),Badge(null),Chart(),Label("After")])',
  'root = Stack([a,Label("OK"),b])\na = Progress([])\nb = Chart("bad")',
  'root = Stack([Label("OK"),Chart({series:[]},25),Progress(50,42),Label("After")])'
];
for (const input of badExtensions) {
  const issues = extendedParser.parse(input).meta.errors.map(e =>
    [e.code, e.component, e.path, e.statementId, e.severity === "warning"]);
  const runtime = createRendererRuntime({library: extendedLibrary, callbacks: () => ({ onError() {} })});
  runtime.mount();
  try {
    const {tree} = runtime.render(input, false);
    const labels = tree.root.props.children.filter(child => child.typeName === "Label").map(child => child.props.text);
    assert.deepEqual(JSON.parse(native("--extended-issues", input)), {issues, labels}, input);
  } finally {
    runtime.unmount();
  }
}
console.log("Matched mixed component diagnostics and surviving siblings for",badExtensions.length,"programs");
const plots = [
  ['Chart({geo:{map:"world"},series:[{type:"scatter",coordinateSystem:"geo",data:[{name:"Singapore",value:46},',
   '{name:"Japan",value:132}]', '}]})'],
  ['Chart({series:{type:"bar",data:[4,', '12,', '32]', '}})'],
  ['Chart({series:[{type:"line",data:[1,2]},{type:"bar",data:[3,', '4]', '}]})'],
  ['Chart({geo:{map:"world"},series:{type:"scatter",coordinateSystem:"geo"},dataset:[{source:[["Singapore",46],',
   '["Japan",132]]', '}]})'],
  ['Chart({series:[{type:"bar"}],dataset:{source:[["A",1],', '["B",2]]', '}})']
];
const inlineOptions = [];
for (const chunks of plots) {
  chunks[0] = "root = Stack([plot])\nplot = " + chunks[0];
  const reader = createStreamingParser(extended, "Stack");
  let source = "";
  for (const chunk of chunks) {
    const result = reader.set(source += chunk);
    assert.deepEqual(result.meta.errors, [], source);
    inlineOptions.push(result.root.props.children[0].props.option);
  }
}
assert.deepEqual(JSON.parse(native("--inline-plots", JSON.stringify(plots))), JSON.parse(JSON.stringify(inlineOptions)));
console.log("Matched", inlineOptions.length, "inline gCharts option frames");
const rolloutEvents = [], rolloutFrames = [];
const rollout = createRendererRuntime({
  library: extendedLibrary,
  callbacks: () => ({ onAction: event => rolloutEvents.push(event), onError: errors => assert.deepEqual(errors, []) })
});
rollout.mount();
try {
  let page;
  const press = async index => {
    const button = page.tree.root.props.children[3].props.children[index].props;
    await page.view.triggerAction(button.label, undefined, button.action);
  };
  const capture = async (source, streaming) => {
    rollout.render(source, streaming);
    rollout.commit();
    page = rollout.render(source, streaming);
    const [header, progress, map, tools, result] = page.tree.root.props.children;
    const frame = { status: header.props.children[1].props.text, average: progress.props.value,
      pending: tools.props.children[0].props.checked, option: map.props.option };
    if (result.typeName === "Table") {
      const [names, values] = result.props.columns.map(col => col.props.data);
      frame.rows = names.map((name, i) => [name, values[i]]);
    } else {
      assert.equal(result.typeName, "BarChart");
      frame.labels = result.props.labels;
      frame.values = result.props.series[0].props.values;
    }
    if (!streaming) {
      await press(2);
      assert.equal(rolloutEvents.length, 1);
      frame.event = rolloutEvents.pop();
    }
    rolloutFrames.push(frame);
  };
  for (const row of dashboard.matchAll(/^    \{name:.*\},\r?$/gm))
    await capture(dashboard.slice(0, row.index + row[0].length), true);
  assert.deepEqual(rolloutFrames.map(f => f.values.length), [1,2,3]);
  await capture(dashboard, false);
  for (const change of ["filter","view","all","view"]) {
    if (change === "view") await press(1);
    else page.view.store.set("$pending", change === "filter");
    await capture(dashboard, false);
  }
} finally {
  rollout.unmount();
}
assert.deepEqual(JSON.parse(native("--dashboard", dashboard)), JSON.parse(JSON.stringify(rolloutFrames)));
console.log("Matched", rolloutFrames.length, "extended ReactUI dashboard states and",
  rolloutFrames.filter(f => f.event).length, "assistant events");

// Compare the actual mouse events dispatched to native gUIkits controls with
// the selection helpers used by the pinned React UI Chips and OptionCards.
const selectionModule = new URL("./selectionFieldUtils.js",
  pathToFileURL(require.resolve("@openuidev/react-ui/genui-lib")));
const { normalizeSelection, toggleSelection } = await import(selectionModule.href);
const { source: optionsSource, frames: optionFrames } = JSON.parse(native("--options"));
const optionTree = parser.parse(optionsSource);
assert.deepEqual(optionTree.meta.errors, []);
const storage = new Map();
for (const { field, indices, value } of optionFrames) {
  const { type, defaultValue, items } = optionTree.root.props.children.find(c => c.props.name === field).props;
  let current = normalizeSelection(type, storage.get(field), defaultValue);
  for (const index of indices) {
    const item = items[index].props;
    if (!item.disabled) current = toggleSelection(type, current, item.value);
  }
  // Empty native scalar fields use "" for a cleared selection.
  storage.set(field, type === "single" ? current[0] ?? "" : current);
  assert.deepEqual(value, storage.get(field), field);
}
console.log("Matched", optionFrames.length, "single and multiple chip/card edits including disabled options");

const regions = examples.find(page => page.includes("site = sites[$index]"));
assert.ok(regions);
const referenceRegions = [];
const events = [];
const inspector = createRendererRuntime({ library: openuiLibrary,
  callbacks: () => ({ onAction: e => events.push(e), onError: issues => assert.deepEqual(issues, []) }) });
inspector.mount();
try {
  let current;
  const press = async i => {
    const button = current.tree.root.props.children[4].props.buttons[i];
    await current.view.triggerAction(button.props.label, undefined, button.props.action);
  };
  for (const button of [null, 1, 1, 1, 0, 0]) {
    if (button !== null) await press(button);
    inspector.render(regions, false);
    inspector.commit();
    current = inspector.render(regions, false);
    const [, summary, chart, table] = current.tree.root.props.children;
    const health = summary.props.children[0].props.children[1].props.text;
    const values = chart.props.series[0].props.values;
    const errors = table.props.columns[2].props.data;
    await press(2);
    assert.equal(events.length, 1);
    referenceRegions.push({ health, values, errors, event: events.pop() });
  }
} finally {
  inspector.unmount();
}
assert.deepEqual(JSON.parse(native("--regions", regions)), JSON.parse(JSON.stringify(referenceRegions)));
console.log("Matched", referenceRegions.length, "indexed region views and assistant event payloads");

// Compare actual action execution, including captured loop variables and
// updates to the array used by the table. Every position is exercised twice.
const tickets = examples.find(page => page.includes("tickets = Table("));
assert.ok(tickets);
const referenceEdits = [];
for (const reverse of [false, true]) {
  for (let row = 0; row < 3; ++row) {
    const errors = [];
    const rt = createRendererRuntime({ library: openuiLibrary,
      callbacks: () => ({ onError: issues => errors.push(...issues) }) });
    rt.mount();
    try {
      const render = () => {
        rt.render(tickets, false);
        rt.commit();
        const { view, tree } = rt.render(tickets, false);
        const [, sort, table, editor, status] = tree.root.props.children;
        return { view, sort, table, editor, status };
      };
      const click = async (page, button, form) => {
        await page.view.triggerAction(button.props.label, form, button.props.action);
        return render();
      };
      let page = render();
      if (reverse) page = await click(page, page.sort);
      page = await click(page, page.table.props.columns[2].props.data[row]);
      const title = page.editor.props.title;
      const draft = page.view.store.get("$draft");
      assert.equal(page.view.store.get("$open"), true);
      page.view.store.set("$draft", "Revised 👩🏽‍💻");
      const form = page.editor.props.children[0].props;
      page = await click(page, form.buttons.props.buttons[0], form.name);
      assert.equal(page.view.store.get("$open"), false);
      assert.deepEqual(errors, []);
      referenceEdits.push({ title, draft, status: page.status.props.text, rows: page.table.props.columns[1].props.data });
    } finally {
      rt.unmount();
    }
  }
}
assert.deepEqual(JSON.parse(native("--tickets", tickets)), referenceEdits);
console.log("Matched", referenceEdits.length, "sorted ticket edits, modal state and resulting rows");

// Exercise the official renderer's tool provider. Replay each response in
// C++, comparing which tools were called, their arguments and the visible
// state after each action, including the failed writes.
const tasks = examples.find(page => page.includes('Query("demo_tasks"'));
assert.ok(tasks);
const first = { id: "1", title: "Release", stage: "todo" };
const added = { id: "2", title: "Review", stage: "todo" };
const done = { ...added, title: "Review ✓", stage: "done" };
const initial = { rows: [first] };
const steps = [
  { button: "create", edits: { "newTask-title": first.title }, error: "Duplicate" },
  { button: "create", edits: { "newTask-title": added.title }, reply: { rows: [first, added] } },
  { button: "board-c3-b2", edits: {} },
  { button: "save", edits: { "edit-draft": first.title }, error: "Duplicate" },
  { button: "save", edits: { "edit-draft": done.title, "edit-stage": done.stage }, reply: { rows: [first, done] } },
  { button: "board-c3-b1", edits: {} },
  { button: "erase", edits: {}, reply: { rows: [done] } }
];
const calls = [], states = [], unexpected = [];
let response = initial, failure;
const providers = Object.fromEntries(["demo_tasks", "demo_add", "demo_change", "demo_drop"].map(name =>
  [name, async args => {
    calls.push([name, args]);
    if (name === "demo_tasks") return response;
    if (failure) throw new Error(failure);
    return {};
  }]));
const runtime = createRendererRuntime({
  library: openuiLibrary, toolProvider: () => providers,
  callbacks: () => ({ onError: issues => unexpected.push(...issues.filter(e => e.code !== "tool-error")) })
});
runtime.mount();
try {
  const render = () => {
    runtime.render(tasks, false);
    runtime.commit();
    const { view, tree } = runtime.render(tasks, false);
    const [, form, feedback, board, editor] = tree.root.props.children;
    const [edit, issue] = editor.props.children;
    const [titles, tags, buttons] = board.props.columns.map(column => column.props.data);
    const open = view.store.get("$open");
    return { view, form, edit, buttons, snapshot: [view.store.get("$title"), open,
      open ? view.store.get("$draft") : "", Boolean(feedback || (open && issue)),
      titles.map((v, i) => [v, tags[i].props.text])] };
  };
  render();
  await new Promise(resolve => setImmediate(resolve));
  for (const { button, edits, reply, error } of steps) {
    const { view } = render();
    for (const [field, value] of Object.entries(edits)) view.store.set("$" + field.split("-")[1], value);
    const page = render();
    const form = button === "create" ? page.form : button.startsWith("board-") ? null : page.edit;
    const target = form ? form.props.buttons.props.buttons.find(b => b.statementId === button)
                        : page.buttons[Number(button.split("-b")[1]) - 1];
    assert.ok(target, JSON.stringify({ button, calls, states, page: page.snapshot }));
    failure = error;
    if (reply) response = reply;
    await page.view.triggerAction(target.props.label, form?.props.name, target.props.action);
    // A query refresh may settle after triggerAction has resolved.
    await new Promise(resolve => setImmediate(resolve));
    states.push(render().snapshot);
  }
  assert.deepEqual(unexpected, []);
  assert.deepEqual(JSON.parse(native("--task-flow", JSON.stringify({ source: tasks, initial, steps }))), { calls, states });
  console.log("Matched", calls.length, "query and mutation calls and", states.length, "task list actions");
} finally {
  runtime.unmount();
}
