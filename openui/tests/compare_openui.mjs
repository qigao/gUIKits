// Optional differential test. The desktop library has no JavaScript dependency.
import { createRequire } from "node:module";
import { readFileSync } from "node:fs";
import { resolve } from "node:path";
import { execFileSync } from "node:child_process";
import { mock } from "node:test";
import assert from "node:assert/strict";

const [, , binary, prefix = "."] = process.argv;
assert(binary, "Pass the path to the openui_test executable");
process.env.OPENUI_TELEMETRY_DISABLED = "1";
const require = createRequire(resolve(prefix, "package.json"));
const { buildMessage, parseMessage, mergeStatements, createParser, createStreamingParser, evaluate,
        parseExpression, tokenize, defineFunction, defineAction, createLibrary,
        createQueryManager } = require("@openuidev/lang-core");
const { createRendererRuntime } = require("@openuidev/lang-core/runtime");
const { z } = require("zod/v4");
const native = (op, input = "") => execFileSync(binary, [op], { input, encoding: "utf8" });
const schema = JSON.parse(native("--schema"));
const prompt = native("--prompt");
for (const name of Object.keys(schema.properties)) assert(prompt.includes(name + "("));
const parser = createParser(schema, "Stack");
const programs = [
  '$q = "hello"\n$on = true\nroot = Stack([q,active,choice])\nq = Input("Search",$q)\nactive = Checkbox("Active",$on)\nchoice = Select("Pick",$q,[{key:"hello",text:"Hello"}])',
  '$n = 1\nroot = Stack([go])\ngo = Button("Go",Action([@Set($n,$n+1),@Reset($n)]))',
  readFileSync(new URL("../docs/agent_streaming_ui/dashboard.openui", import.meta.url), "utf8"),
  'root = Card("Server", [label, cpu])\ncpu = Progress(75)\nlabel = Label("CPU")',
  'root = Stack([cpu])\ncpu = Progress(45)\ncpu = Progress(85)',
  'root = Grid(2, [x, y])\nx = TextContent("👩🏽‍💻")\ny = Badge("Ready", "green")',
  'root = Card(null, [row])\nrow = Row([a,b])\nb = Label("B")\na = Label("A")',
  'root = Stack([t])\nt = Label(msg)\nmsg = "Hello \\"world\\""',
];

function flatten(node) {
  const { props, statementId } = node;
  let value = props.title ?? props.text ?? props.value ?? "";
  const ref = props.checked ?? props.value;
  if (ref?.k === "StateRef") value = props.label + "\t" + ref.n;
  if (props.action) {
    for (const step of props.action.args[0].els) value += "\t" + step.name + " " + step.args[0].n;
  }
  return [statementId + "\t" + value, ...(props.children ?? []).flatMap(flatten)];
}
for (const program of programs) {
  const result = parser.parse(program);
  assert.deepEqual(result.meta.errors, []);
  const stream = createStreamingParser(schema, "Stack");
  for (let i = 1; i < program.length; i += 7) stream.set(program.slice(0, i));
  const expected = flatten(result.root);
  assert.deepEqual(flatten(stream.set(program, true).root), expected);
  const actual = native("--compare", program).replaceAll("\r", "").split("\n").slice(0, -1);
  assert.deepEqual(actual, expected);
}
console.log("Matched component order, statement IDs, selected values, bindings and action targets for", programs.length, "programs");

// The map uses the Native schema. Compare the option handed to gCharts,
// the synchronized table and the review payload without a JS map renderer.
const gallery = readFileSync(new URL("../docs/agent_streaming_ui/openui_gallery.md", import.meta.url), "utf8");
const mapSource = gallery.replaceAll("\r", "").match(/^```openui-native\n([\s\S]*?)\n```$/m)[1];
assert.deepEqual(parser.parse(mapSource).meta.errors, []);
const mapEvents = [], mapFrames = [];
const mapRuntime = createRendererRuntime({
  library: { ...createLibrary({components: []}), root: "Stack", toJSONSchema: () => schema },
  callbacks: () => ({ onAction: event => mapEvents.push(event), onError: errors => assert.deepEqual(errors, []) })
});
mapRuntime.mount();
try {
  let current;
  const capture = async (source, streaming) => {
    mapRuntime.render(source, streaming);
    mapRuntime.commit();
    current = mapRuntime.render(source, streaming);
    const [, plot, tools, details] = current.tree.root.props.children;
    const frame = { option: plot.props.option, rows: details.props.rows };
    if (!streaming) {
      const ask = tools.props.children[2].props;
      await current.view.triggerAction(ask.text, undefined, ask.action);
      assert.equal(mapEvents.length, 1);
      frame.event = mapEvents.pop();
    }
    mapFrames.push(frame);
  };
  for (const row of mapSource.matchAll(/^    \{name:.*\},$/gm))
    await capture(mapSource.slice(0, row.index + row[0].length), true);
  assert.deepEqual(mapFrames.map(frame => frame.rows.length), [1,2,3]);
  await capture(mapSource, false);
  for (const change of ["alerts","scale","all","scale"]) {
    if (change === "scale") {
      const toggle = current.tree.root.props.children[2].props.children[1].props;
      await current.view.triggerAction(toggle.text, undefined, toggle.action);
    } else current.view.store.set("$alerts", change === "alerts");
    await capture(mapSource, false);
  }
} finally {
  mapRuntime.unmount();
}
assert.deepEqual(JSON.parse(native("--map",mapSource)), JSON.parse(JSON.stringify(mapFrames)));
console.log("Matched",mapFrames.length,"Native map and table frames including",mapFrames.filter(f => f.event).length,"assistant events");

// Compare concrete function values, independent of either library's presentation.
const rows = '[{id:"a",n:3},{id:"b",n:"10"},{id:"c",n:3}]';
const expressions = [
  ...["Count", "First", "Last", "Sum", "Avg", "Min", "Max"].flatMap(name =>
    ["@" + name + "([])", "@" + name + '(["4",true,null,-1])']),
  '@Round([-1.5,1.5,2.2,[-0.5,1.4]])', '@Round(7.333,1)', '@Round(255,-1)',
  '"Average " + @Round(@Avg([2,10,10]),1)',
  '@Abs([false,"-3.5",null])', '@Ceil([1.2,-3.1])', '@Floor([-1.2,4.5])',
  "@Sort(" + rows + ',"n","desc")', '@Sort(["20","3","4"],"")',
  '@Sort(["Z","a","Zoo","bee","Beta","zoo","ALPHA","aBc","abc","Alpha","ABC","A"],"")',
  '@Sort(["20","aa","3","B","10",""],"")',
  '@Sort([{x:20,id:1},{x:"3",id:2},{x:3,id:3},{x:null,id:4},{x:"a",id:5},{x:"b",id:6},{x:"",id:7},{x:false,id:8}],"x","desc")',
  '@Sort(["Tokyo","新加坡","API","api","cache","上海","东京","Worker","12","2"],"")',
  '@Sort(["v2","v10","v01","v1","v2-b","v2_A","V3"],"")',
  '@Sort(["a","A","a-a","aA","A-a","_x","-x","x.y","#x","x"],"")',
  '@Sort(["API","api","Api","aPI","ApI","aPi","apI","APi"],"")',
  '@Sort(["2","2.00","02",2,"X",1],"")',
  '@Filter([{a:{b:"👩🏽‍💻"}},{a:{b:"🇸🇬"}}],"a.b","contains","🇸🇬")',
  ...["==", "!=", "<", "<=", ">", ">="].map(op => '@Filter(' + rows + ',"n","' + op + '",10)'),
  '@Each(' + rows + ',"r",[r.id,r.n + " ms"])',
  '@Each([1,2],"i",@Each([2,3],"j",i*j))',
  '@Count(@Filter(' + rows + ',"n",">",4))',
  rows + '[1].id', rows + '.n[1]', rows + '.length',
  '@Sort(' + rows + ',"n","desc")[0].id',
  '@Each(' + rows + ',"r",r["id"] + r.n)',
  '[[1,2],[3,4]][1][0]', '[["a",1],["b",2]].0', '[[1,2],[3,4]].1',
  '[10,20,30][1 + 1]', '[10,20][true ? 1 : 0]', '[10,20]["1"]', '[10,20]["bad"]',
  '[[10][-1],[10][1],[10][0.5],[10][null],null[0],{}.absent]',
  '{"unit price":4}["unit " + "price"]', '{"0":"zero"}[0]', '{length:99}.length',
  '[{length:8}].length', '"🇸🇬👩🏽‍💻".length', '"A🚀中"[3]', '"abc"["length"]',
  '@Filter([[1,2],[3]],"0",">",2)', '@Filter([{tags:[]},{tags:[1]}],"tags.length",">",0)',
  '["1"==1,1==true,0==false,""==false,"01"=="1","01"==1,null==0,null==null]',
  '[1.0==1,1e0!=1,"no"==0,[]==[],{}=={},[1]==1,[]==false,["a"]=="a"]',
  '[null+4,5/null,8%0,5/"2",true*4,"bad"-2,-"4",1+[1],"x"<"b","5">2]',
  '["0x10"-1,"0b101"*2,"0o10"/4,"+2.5"*2,"　3 "+1,"　3 "*2]',
  '["tag" + null,null + "!", "v:" + [1,null,2,["a","b"],{}], "x" + {a:1}]',
  '[0.0 ? 1 : 2,-0 || 7,!0e1,0 && 5,1 && "ok","" || "x",[] && true]',
  '@Filter(["1",1,true,"01",0,false,null],"","==",1)',
  '@Filter([null,0,false,"",[],[1],{}],"","==",null)',
  '@Filter([null,0,false,"",[],[1],{}],"","==","")',
  '@Filter([null,0,false,"",[],[1],{}],"","==",[])',
  '@Filter([1,"1","01",true,{}],"","==",[1])',
  '@Filter(["[object Object]","",1,null,false,{}],"","==",{})',
  '@Filter([0,1,[1],"1","A"],"","<",[2])',
  '@Filter([{a:"ABC"},{a:"abc"}],"a","contains","a")',
  '@Each([["a","b"],["c","d"]],"r",r[r.length-1])',
];
for (const expr of expressions) {
  const expected = evaluate(parseExpression(tokenize(expr)), { resolveRef: name => assert.fail(name) });
  const actual = JSON.parse(native("--evaluate", expr)).value;
  assert.deepEqual(actual, JSON.parse(JSON.stringify(expected)), expr);
}
console.log("Matched", expressions.length, "evaluated expressions");

const fmt = defineFunction({
  name: "Fmt", description: "Add a delta and prefix",
  params: z.object({value: z.number(), delta: z.number().default(1), caption: z.string().optional()}),
  returns: z.string(),
  fn: ({ value, delta, caption }) => (caption ?? "") + String(value + delta),
});
const spec = createLibrary({components: [], functions: [fmt]}).toJSONSchema().functions;
const custom = JSON.parse(native("--function-schema"));
assert.deepEqual(custom.functions, spec);
assert.deepEqual(Object.keys(custom.functions.Fmt.params.properties), ["value", "delta", "caption"]);
const withFunctions = createParser(custom, "Stack");
const calls = [
  '@Fmt(1)', '@Fmt(7,null,"🇸🇬 ")', '@Fmt(7,2,"X")', '@Fmt(7,null)',
  '@Fmt(@Max([3,4]),-2)', '@Each([3,4],"x",@Fmt(x,1,"v"))',
];
for (const expr of calls) {
  const expected = evaluate(parseExpression(tokenize(expr)), {
    functions: { Fmt: { ...spec.Fmt, fn: fmt.fn } }, reportError: message => assert.fail(message),
  });
  assert.deepEqual(JSON.parse(native("--custom-evaluate", expr)).value, expected, expr);
  if (typeof expected === "string") {
    const result = withFunctions.parse("root = Stack([a])\na = Label(" + expr + ")");
    assert.deepEqual(result.meta.errors, [], expr);
  }
}
console.log("Matched custom function schema and", calls.length, "calls");

// Compare actual onAction payloads, including defaults, empty context,
// component type wrappers and the host-selected form projection.
const actionLibrary = createLibrary({ components: [], actions: [
  defineAction({ name: "Review", description: "Review samples",
    params: z.object({ tag: z.string(), format: z.enum(["plain", "markdown"]).default("plain"),
                       extra: z.boolean().optional() }) }),
  defineAction({ name: "Ping", description: "Signal", params: z.object({}) }),
  defineAction({ name: "FindPeak", description: "Find peak latency in the selected samples",
    params: z.object({ service: z.enum(["api", "worker"]), samples: z.array(z.unknown()) }) }),
  defineAction({ name: "Inspect", description: "",
    params: z.object({ payload: z.record(z.string(), z.unknown()), index: z.number(), context: z.any().optional() }) }),
] });
const actionSchema = JSON.parse(native("--action-schema"));
assert.deepEqual(actionSchema.actions, actionLibrary.toJSONSchema().actions);
assert.deepEqual(Object.keys(actionSchema.actions.Review.params.properties), ["tag", "format", "extra"]);
const actionParser = createParser(actionSchema, "Stack");
const plans = [
  ['Action([@Review("🇸🇬"),@ToAssistant("Explain",{times:["10:00","10:01"],ms:[48,124]}),@Ping()])', "none"],
  ['Action([@Review("A",null,false),@Review("B","markdown",true),@OpenUrl("https://example.org"),' +
   '@ToAssistant("Review form"),@ToAssistant("Review selection",{id:42})])', "named"],
  ['Action([@ToAssistant("Without fields"),@ToAssistant("False",false)])', "none"],
  ['Action([@FindPeak("api",[{time:"10:04",ms:156},{time:"10:01",ms:124}]),' +
   '@Inspect({times:["10:04","10:01"],metadata:{unit:"ms"}},1,[false,42])])', "none"],
  ['Action([@ToAssistant("Ask"),@ToAssistant("Empty",null),@ToAssistant("Boolean",false),' +
   '@ToAssistant("Zero",0),@ToAssistant("String",""),@ToAssistant("Array",[1,true,"👩🏽‍💻"])])', "flat"],
];
let eventCount = 0;
let turnCount = 0;
for (const [expr, mode] of plans) {
  const parsed = actionParser.parse('root = Stack([go])\ngo = Button("Review",onPress)\nonPress = ' + expr);
  assert.deepEqual(parsed.meta.errors, [], expr);
  const events = [];
  const runtime = createRendererRuntime({ library: actionLibrary,
    callbacks: () => ({ onAction: event => events.push(event), onError: errors => assert.deepEqual(errors, []) }) });
  runtime.mount();
  try {
    const { view } = runtime.render(null, false);
    runtime.commit();
    const form = mode === "named" ? "report" : undefined;
    if (mode !== "none") {
      view.setFieldValue(form, "Input", "title", "🇸🇬 👩🏽‍💻");
      view.setFieldValue(form, "Checkbox", "live", false);
      view.setFieldValue(form, "Select", "service", "api");
    }
    const plan = evaluate(parsed.root.props.children[0].props.action, view.evaluationContext);
    await view.triggerAction("Review", form, plan);
    assert.ok(events.length > 0);
    const actual = JSON.parse(native("--action-events", JSON.stringify([expr, mode])));
    assert.deepEqual(actual, JSON.parse(JSON.stringify(events)), expr);
    eventCount += events.length;
    // The documented react-ui user-turn format uses the same projected
    // form as the event. Only the first slot is mandatory.
    const expectedTurns = events.filter(e => e.type === "continue_conversation").map(e => {
      const content = e.humanFriendlyMessage;
      const context = ["User clicked: " + content];
      if (Object.keys(e.formState).length || "context" in e.params) context.push(e.formState);
      if ("context" in e.params) context.push(e.params.context);
      return parseMessage(buildMessage({content, context, end: true}));
    });
    const turns = JSON.parse(native("--user-turns", JSON.stringify([expr, mode])));
    assert.deepEqual(turns.map(wire => parseMessage(wire)), expectedTurns, expr);
    turnCount += turns.length;
  } finally {
    runtime.unmount();
  }
}
console.log("Matched custom action schema,", eventCount, "renderer events and", turnCount, "chat turns");

const manager = createQueryManager({ callTool: async (tool, args) => {
  assert.equal(tool, "save_item");
  if (args.count === 8) throw new Error('Busy "🔒"');
  return {id: 7};
}});
manager.registerMutations([{statementId: "save", toolName: "save_item"}]);
const states = [manager.getMutationResult("save")];
for (const count of [3, 8]) {
  const result = manager.fireMutation("save", {count});
  states.push(manager.getMutationResult("save"));
  assert.equal(await result, count === 3);
  states.push(manager.getMutationResult("save"));
}
manager.dispose();
assert.deepEqual(JSON.parse(native("--mutation-states")), states);
console.log("Matched", states.length, "mutation states");

const report = `$team = "a"
root = Stack([title,summary])
title = Label(source.text)
summary = Label(child.note)
source = Query("get",{team:$team},{text:"waiting",id:0},60)
child = Query("detail",{id:source.id},{note:"..."})`;
const parsed = parser.parse(report);
assert.deepEqual(parsed.meta.errors, []);
const reads = [];
let team = "a";
const queries = createQueryManager({callTool: async (tool, args) => {
  reads.push({tool, args});
  return tool === "get" ? {text: "ready", id: args.team === "a" ? 5 : 9} : {note: "ok"};
}});
const evaluateReport = () => queries.evaluateStatements(parsed.queryStatements, {
  getState: () => team, resolveRef: name => queries.getResult(name),
});
const settle = () => new Promise(setImmediate);
mock.timers.enable({apis: ["setInterval"]});
try {
  evaluateReport();
  assert.equal(queries.getResult("source").text, "waiting");
  assert.equal(queries.getResult("child").note, "...");
  await settle();
  queries.invalidate(["child"]);
  await settle();
  team = "b";
  evaluateReport();
  await settle();
  mock.timers.tick(59999);
  await settle();
  assert.equal(reads.length, 5);
  mock.timers.tick(1);
  await settle();
  assert.equal(reads.length, 6);
} finally {
  queries.dispose();
  mock.timers.reset();
}
assert.deepEqual(JSON.parse(native("--query-calls", report)), reads);
console.log("Matched", reads.length, "query calls across dependency, refresh, state change and timer");

const messages = [
  "legacy text\n", "a\r\nb\r\n", "",
  buildMessage({content: 'root = Label("🇸🇬")\n', context: {formState: {$note: "🌏", $on: true}},
                attributes: {library: "gUIkits@1.0", tag: "a + b/%?&=*!'()~"}, end: true}),
  buildMessage({content: "one\n\ntwo", context: "raw\ncontext"}),
  "draft]]>openui:content?lang=%E4%B8%AD&k=one&k=two\nlast\n]]>openui:end\n",
  "answer\n]]>openui:context\nold\n]]>openui:end\n]]>openui:content\nreplacement",
  "before\n]]>openui:unknown\nskip\n]]>openui:context\nkeep",
  "test ]]>openui:end inside a line\n]]>openui:context\nfirst\n]]>openui:context\nsecond",
  "]]>openui:content?bad=%EE&blank&=unused\r\none\r\ntwo\r\n]]>openui:end\r\n",
  "]]>openui:content\nfirst]]>openui:content\nsecond]]>openui:content?b=1\nthird",
];
const prefixes = messages.flatMap(text => {
  let prefix = "";
  return Array.from(text, ch => prefix += ch);
});
for (const [op, cases] of [["--messages", messages], ["--prefixes", prefixes]]) {
  const actual = native(op, JSON.stringify(cases)).trimEnd().split(/\r?\n/).map(s => JSON.parse(s));
  assert.equal(actual.length, cases.length);
  cases.forEach((wire, i) => {
    const message = parseMessage(wire, {streaming: op === "--prefixes"});
    // C++ retains original context bytes (including JSON whitespace).
    // Check the values read by the official consumer on a native round trip.
    assert.deepEqual(parseMessage(actual[i]), message, JSON.stringify(wire));
    if (message.context === null || typeof message.context === "string")
      assert.equal(actual[i], buildMessage(message), JSON.stringify(wire));
  });
}
console.log("Matched", messages.length, "messages and", prefixes.length, "streaming prefixes");

const archive = {
  content: '$q = ""\n$high = false\nroot = Stack([q,high,summary])\n' +
    'q = Input("Query",$q)\nhigh = Checkbox("High",$high)\n' +
    'summary = Label($q + ($high ? " high" : " all"))',
  attributes: {library: "gUIkits@1.0", title: "Latency 🇸🇬"},
  context: {formState: {$q: "🇸🇬 👩🏽‍💻", $high: true}},
  end: true,
};
const restored = native("--restore", buildMessage(archive)).replaceAll("\r\n", "\n");
assert.deepEqual(parseMessage(restored), archive);
const chatArchive = { ...archive, context: [archive.context.formState] };
const chatRestored = native("--restore-chat", buildMessage(chatArchive)).replaceAll("\r\n", "\n");
assert.deepEqual(parseMessage(chatRestored), chatArchive);
console.log("Restored and re-exported both reference form-state formats");

const base = 'root = Stack([a,b])\na = Label("A")\nb = Label($q)\n$q = defaultQ\ndefaultQ = "B"\n$keep = 0';
const edits = [
  [base, 'a = Label("🇸🇬")'],
  [base, 'root = Stack([a,c,b])\nc = Progress(65)'],
  [base, 'root = Stack([a])'],
  [base, 'root = Stack([a])\nb = null\n$q = null'],
  [base, 'a = null\na = Label("new")'],
  [base, 'a = Label("first")\na = Label("last")'],
  [base, 'root = Stack([b])\nunused = Label("discard")'],
  [base, 'root = Stack([a])\na = $keep ? b : Label("empty")'],
  [base, 'root = Stack([go])\ngo = Button("Go",@Run(save))\nsave = Mutation("save",{q:$q})'],
  [base, 'Added details\n\n```openui-lang\n  b  = Label("details")  \n```'],
  [base, '```openui-lang\na = Label("one")\n```\n\n```openui-lang\nb = Label("two")\n```'],
  [base, ''],
  ['', 'root = Label("start")'],
];
for (const [previous, patch] of edits) {
  const merged = native("--merge", JSON.stringify([previous, patch])).replaceAll("\r\n", "\n");
  assert.equal(merged, mergeStatements(previous, patch), patch);
}
console.log("Matched", edits.length, "incremental merges");
