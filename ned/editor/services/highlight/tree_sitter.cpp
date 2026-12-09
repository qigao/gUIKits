#include "tree_sitter.h"
#include "../../editor_operations.h"
#include "../../editor_state.h"
#include "capture_map.h"
#include "highlight_queries.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <future>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <regex>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {
using ned::highlight::Query;
using ned::highlight::findQuery;

// Compile once per process. Explicit override directories have their own cache.
using QueryKey = std::pair<std::string_view, std::filesystem::path>;
std::mutex gQueryMu;
std::map<QueryKey, TSQuery *> gQueryCache;
std::map<QueryKey, std::shared_future<TSQuery *>> gQueryInflight;

} // namespace

namespace {
struct InputState
{
	const TextBuffer::Snapshot *text = nullptr;
	std::string *scratch = nullptr;
};

const char *tsRead(void *payload, uint32_t byte_index, TSPoint, uint32_t *bytes_read)
{
	auto *st = static_cast<InputState *>(payload);
	if (!st || !st->text || !st->scratch || !bytes_read)
	{
		if (bytes_read)
			*bytes_read = 0;
		return "";
	}
	const size_t sz = st->text->size();
	if (byte_index >= sz)
	{
		*bytes_read = 0;
		return "";
	}
	constexpr size_t kChunk = 4096;
	const size_t want = std::min(kChunk, sz - static_cast<size_t>(byte_index));
	st->scratch->resize(want);
	st->text->copyBytes(byte_index, want, st->scratch->data());
	*bytes_read = static_cast<uint32_t>(want);
	return st->scratch->data();
}
} // namespace

TreeSitter::TreeSitter(std::filesystem::path directory)
    : queryDirectory(directory.lexically_normal()), parser(ts_parser_new())
{
}

TreeSitter::~TreeSitter()
{
	ts_tree_delete(tree);
	ts_parser_delete(parser);
}

// ---------------------------------------------------------------------------
// Span helpers
// ---------------------------------------------------------------------------

void TreeSitter::mergeAdjacent(LineColorSpans &spans)
{
	if (spans.size() < 2)
		return;
	LineColorSpans out;
	out.reserve(spans.size());
	out.push_back(spans[0]);
	for (size_t i = 1; i < spans.size(); ++i)
	{
		ColorSpan &prev = out.back();
		const ColorSpan &cur = spans[i];
		if (prev.end == cur.start && prev.slot == cur.slot)
			prev.end = cur.end;
		else
			out.push_back(cur);
	}
	spans = std::move(out);
}

void TreeSitter::setRange(LineColorSpans &spans, int start, int end, ThemeSlot slot)
{
	if (start >= end)
		return;

	LineColorSpans out;
	out.reserve(spans.size() + 2);
	bool inserted = false;

	for (const ColorSpan &s : spans)
	{
		if (s.end <= start)
		{
			out.push_back(s);
			continue;
		}
		if (s.start >= end)
		{
			if (!inserted)
			{
				out.push_back({start, end, slot});
				inserted = true;
			}
			out.push_back(s);
			continue;
		}
		if (s.start < start)
			out.push_back({s.start, start, s.slot});
		if (!inserted)
		{
			out.push_back({start, end, slot});
			inserted = true;
		}
		if (s.end > end)
			out.push_back({end, s.end, s.slot});
	}
	if (!inserted)
		out.push_back({start, end, slot});

	mergeAdjacent(out);
	spans = std::move(out);
}

static size_t snapSize(const TreeSitter::ParseSnapshot &snap)
{
	return snap.byteLimit ? snap.byteLimit : snap.text.size();
}

int TreeSitter::lineLength(const ParseSnapshot &snap, size_t row)
{
	const size_t n = snap.lineStarts.size();
	if (row >= n)
		return 0;
	const size_t begin = snap.lineStarts[row];
	if (row + 1 < n)
		return static_cast<int>(snap.lineStarts[row + 1] - begin - snap.lineEnding.size());
	return static_cast<int>(snapSize(snap) - begin);
}

void TreeSitter::rowColFromOffset(const ParseSnapshot &snap,
								  size_t offset,
								  int &row,
								  int &column)
{
	if (snap.lineStarts.empty())
	{
		row = 0;
		column = 0;
		return;
	}

	const size_t sep = snap.lineEnding.size();
	const size_t n = snap.lineStarts.size();
	const size_t docSize = snapSize(snap);
	offset = std::min(offset, docSize);

	size_t lo = 0, hi = n - 1;
	while (lo < hi)
	{
		const size_t mid = lo + (hi - lo + 1) / 2;
		if (snap.lineStarts[mid] <= offset)
			lo = mid;
		else
			hi = mid - 1;
	}
	row = static_cast<int>(lo);
	const size_t lineBegin = snap.lineStarts[lo];
	const size_t lineEnd = (lo + 1 < n) ? snap.lineStarts[lo + 1] - sep : docSize;

	if (offset <= lineEnd)
	{
		column = static_cast<int>(offset - lineBegin);
		return;
	}
	if (lo + 1 < n)
	{
		row = static_cast<int>(lo + 1);
		column = 0;
		return;
	}
	column = lineLength(snap, lo);
}

void TreeSitter::markDirtyLines(const ParseSnapshot &snap,
								uint32_t byteStart,
								uint32_t byteEnd,
								std::vector<uint8_t> &dirty)
{
	if (byteStart >= byteEnd || dirty.empty())
		return;
	int sr = 0, sc = 0, er = 0, ec = 0;
	rowColFromOffset(snap, byteStart, sr, sc);
	// end is exclusive; step back one byte for last included line when possible.
	const size_t endPos =
		byteEnd > 0 ? static_cast<size_t>(byteEnd) - 1 : static_cast<size_t>(byteStart);
	rowColFromOffset(snap, endPos, er, ec);
	if (sr > er)
		std::swap(sr, er);
	sr = std::clamp(sr, 0, static_cast<int>(dirty.size()) - 1);
	er = std::clamp(er, 0, static_cast<int>(dirty.size()) - 1);
	for (int r = sr; r <= er; ++r)
		dirty[static_cast<size_t>(r)] = 1;
}

TSPoint TreeSitter::advancePoint(TSPoint point, std::string_view s)
{
	for (unsigned char c : s)
	{
		if (c == '\n')
		{
			++point.row;
			point.column = 0;
		} else
		{
			++point.column;
		}
	}
	return point;
}

// ---------------------------------------------------------------------------
// Query predicates (#match?, #eq?, …)
//
// The C API returns ALL pattern matches; hosts must evaluate predicates.
// Without this, (#match? @constant "^[A-Z]…") still paints every identifier
// as @constant — which made themes look nothing like Neovim.
// ---------------------------------------------------------------------------

namespace {

std::string nodeText(const TreeSitter::ParseSnapshot &snap, TSNode node)
{
	const uint32_t a = ts_node_start_byte(node);
	const uint32_t b = ts_node_end_byte(node);
	if (b <= a || a >= snap.text.size())
		return {};
	const size_t len = std::min(static_cast<size_t>(b - a), snap.text.size() - a);
	std::string out(len, '\0');
	snap.text.copyBytes(a, len, out.data());
	return out;
}

// Text of the first capture in `match` whose capture index equals `captureIndex`.
std::string captureTextByIndex(const TreeSitter::ParseSnapshot &snap,
							   const TSQueryMatch &match,
							   uint32_t captureIndex)
{
	for (uint16_t i = 0; i < match.capture_count; ++i)
	{
		if (match.captures[i].index == captureIndex)
			return nodeText(snap, match.captures[i].node);
	}
	return {};
}

// Capture index from a Capture-step value_id (same id as capture names).
// Query files have a small, fixed set of #match? patterns. Compile once.
const std::regex *cachedRegex(const std::string &pattern)
{
	static std::mutex mu;
	static std::unordered_map<std::string, std::optional<std::regex>> cache;
	std::lock_guard<std::mutex> lock(mu);
	auto it = cache.find(pattern);
	if (it == cache.end())
	{
		try
		{
			it =
				cache.emplace(pattern, std::regex(pattern, std::regex::ECMAScript)).first;
		} catch (const std::regex_error &)
		{
			it = cache.emplace(pattern, std::nullopt).first;
		}
	}
	return it->second ? &*it->second : nullptr;
}

bool regexFullMatch(const std::string &text, const std::string &pattern)
{
	// Tree-sitter / nvim use Rust-style regex; ECMAScript covers the
	// common ^…$ identifier conventions in grammar highlights.
	// tree-sitter #match? uses "find" semantics (Rust Regex::is_match),
	// not full-string only — so ^[A-Z] matches ClassName, not only "A".
	const std::regex *re = cachedRegex(pattern);
	return re && std::regex_search(text, *re);
}

// Returns false if any predicate fails (match should be discarded).
bool predicatesPass(TSQuery *query,
					const TSQueryMatch &match,
					const TreeSitter::ParseSnapshot &snap)
{
	uint32_t stepCount = 0;
	const TSQueryPredicateStep *steps =
		ts_query_predicates_for_pattern(query, match.pattern_index, &stepCount);
	if (!steps || stepCount == 0)
		return true;

	// Walk steps; each predicate is [String op] [args…] [Done].
	uint32_t i = 0;
	while (i < stepCount)
	{
		if (steps[i].type == TSQueryPredicateStepTypeDone)
		{
			++i;
			continue;
		}
		if (steps[i].type != TSQueryPredicateStepTypeString)
		{
			// Unexpected; skip to next Done.
			while (i < stepCount && steps[i].type != TSQueryPredicateStepTypeDone)
				++i;
			if (i < stepCount)
				++i;
			continue;
		}

		uint32_t opLen = 0;
		const char *opPtr =
			ts_query_string_value_for_id(query, steps[i].value_id, &opLen);
		const std::string_view op(opPtr, opLen);
		++i;

		// Collect args until Done.
		struct Arg
		{
			bool isCapture = false;
			uint32_t id = 0; // capture index or string id
		};
		std::vector<Arg> args;
		while (i < stepCount && steps[i].type != TSQueryPredicateStepTypeDone)
		{
			Arg a;
			if (steps[i].type == TSQueryPredicateStepTypeCapture)
			{
				a.isCapture = true;
				a.id = steps[i].value_id;
			} else if (steps[i].type == TSQueryPredicateStepTypeString)
			{
				a.isCapture = false;
				a.id = steps[i].value_id;
			}
			args.push_back(a);
			++i;
		}
		if (i < stepCount && steps[i].type == TSQueryPredicateStepTypeDone)
			++i;

		auto argText = [&](const Arg &a) -> std::string {
			if (a.isCapture)
				return captureTextByIndex(snap, match, a.id);
			uint32_t n = 0;
			const char *s = ts_query_string_value_for_id(query, a.id, &n);
			return std::string(s, n);
		};

		// Unsupported predicates (nvim #lua-match?, #set!, etc.): ignore so
		// the structural match still applies (best-effort).
		if (op == "match?" || op == "not-match?")
		{
			if (args.size() < 2 || !args[0].isCapture || args[1].isCapture)
				continue;
			const std::string text = argText(args[0]);
			const std::string pat = argText(args[1]);
			const bool matched = regexFullMatch(text, pat);
			if (op == "match?" && !matched)
				return false;
			if (op == "not-match?" && matched)
				return false;
		} else if (op == "eq?" || op == "not-eq?")
		{
			if (args.size() < 2)
				continue;
			const std::string a = argText(args[0]);
			const std::string b = argText(args[1]);
			const bool eq = (a == b);
			if (op == "eq?" && !eq)
				return false;
			if (op == "not-eq?" && eq)
				return false;
		} else if (op == "any-of?")
		{
			if (args.size() < 2 || !args[0].isCapture)
				continue;
			const std::string text = argText(args[0]);
			bool any = false;
			for (size_t k = 1; k < args.size(); ++k)
			{
				if (text == argText(args[k]))
				{
					any = true;
					break;
				}
			}
			if (!any)
				return false;
		}
		// else: #set!, #is?, #lua-match?, … — ignore
	}
	return true;
}

} // namespace

// ---------------------------------------------------------------------------
// Query → ranges
// ---------------------------------------------------------------------------

void TreeSitter::runQuery(TSQuery *query,
						  TSTree *tree,
						  const ParseSnapshot &snap,
						  uint32_t byteStart,
						  uint32_t byteEnd,
						  ColorRangeMap &colors,
						  int rowBase,
						  const std::vector<TSRange> &includedRanges)
{
	auto fillRange = [&](uint32_t start, uint32_t end, ThemeSlot slot) {
		if (start >= end)
			return;
		int sr, sc, er, ec;
		rowColFromOffset(snap, start, sr, sc);
		rowColFromOffset(snap, end, er, ec);
		for (int r = sr; r <= er; ++r)
		{
			const int idx = r - rowBase;
			if (idx < 0 || idx >= static_cast<int>(colors.size()))
				continue;
			const int lineLen = lineLength(snap, static_cast<size_t>(r));
			const int a = std::clamp(r == sr ? sc : 0, 0, lineLen);
			const int b = std::clamp(r == er ? ec : lineLen, 0, lineLen);
			if (a < b)
				setRange(colors[static_cast<size_t>(idx)], a, b, slot);
		}
	};

	// Collect captures then apply weak → strong so function/type beat @variable.
	// @none (e.g. f-string interpolation) punches holes in @string spans.
	struct Hit
	{
		uint32_t start = 0;
		uint32_t end = 0;
		int priority = 0;
		std::string_view capture;
	};
	std::vector<Hit> hits;
	std::vector<std::pair<uint32_t, uint32_t>> noneHoles;
	hits.reserve(256);

	TSQueryCursor *cursor = ts_query_cursor_new();
	if (byteEnd > byteStart)
		ts_query_cursor_set_byte_range(cursor, byteStart, byteEnd);
	ts_query_cursor_exec(cursor, query, ts_tree_root_node(tree));

	TSQueryMatch match;
	while (ts_query_cursor_next_match(cursor, &match))
	{
		if (!predicatesPass(query, match, snap))
			continue;

		for (uint32_t i = 0; i < match.capture_count; ++i)
		{
			TSNode node = match.captures[i].node;
			uint32_t name_length = 0;
			const char *name_ptr = ts_query_capture_name_for_id(
				query, match.captures[i].index, &name_length);
			const std::string_view cap{name_ptr, name_length};
			// nvim helper captures like @_parent are not highlight roles.
			if (!cap.empty() && cap.front() == '_')
				continue;

			const uint32_t a = ts_node_start_byte(node);
			const uint32_t b = ts_node_end_byte(node);
			if (isNoneCapture(cap))
			{
				if (a < b)
					noneHoles.push_back({a, b});
				continue;
			}

			const int prio = capturePriority(cap);
			// Skip injection / non-color captures.
			if (prio <= 10)
				continue;

			hits.push_back(Hit{a, b, prio, cap});
		}
	}
	ts_query_cursor_delete(cursor);

	std::sort(noneHoles.begin(), noneHoles.end());
	// Merge overlapping holes for subtractRanges.
	if (!noneHoles.empty())
	{
		std::vector<std::pair<uint32_t, uint32_t>> merged;
		merged.push_back(noneHoles[0]);
		for (size_t i = 1; i < noneHoles.size(); ++i)
		{
			auto &last = merged.back();
			if (noneHoles[i].first <= last.second)
				last.second = std::max(last.second, noneHoles[i].second);
			else
				merged.push_back(noneHoles[i]);
		}
		noneHoles = std::move(merged);
	}

	// Expand string hits: clip out @none ranges (nvim interpolation reset).
	std::vector<Hit> expanded;
	expanded.reserve(hits.size() + noneHoles.size());
	for (const Hit &h : hits)
	{
		if (isStringCapture(h.capture) && !noneHoles.empty())
		{
			for (const auto &[a, b] : subtractRanges(h.start, h.end, noneHoles))
				expanded.push_back(Hit{a, b, h.priority, h.capture});
		} else
			expanded.push_back(h);
	}

	std::stable_sort(expanded.begin(), expanded.end(), [](const Hit &a, const Hit &b) {
		if (a.priority != b.priority)
			return a.priority < b.priority; // low first, high last (wins)
		return a.start < b.start;
	});

	for (const Hit &h : expanded)
	{
		const auto slot = themeSlotForCapture(h.capture);
		if (includedRanges.empty())
		{
			fillRange(h.start, h.end, slot);
			continue;
		}
		// A multiline inline capture can span a Markdown block continuation.
		auto range = std::partition_point(includedRanges.begin(), includedRanges.end(),
			[&](const TSRange &item) { return item.end_byte <= h.start; });
		for (; range != includedRanges.end() && range->start_byte < h.end; ++range)
			fillRange(std::max(h.start, range->start_byte), std::min(h.end, range->end_byte), slot);
	}
}

ColorRangeMap TreeSitter::colorMarkdown(TSQuery *blockQuery,
										const Query &inlineGrammar,
										TSTree *blocks,
										const ParseSnapshot &snap,
										const std::function<bool()> &canceled)
{
	ColorRangeMap colors(snap.lineStarts.size());
	if (!blockQuery)
		return colors;
	runQuery(blockQuery, blocks, snap, 0, static_cast<uint32_t>(snapSize(snap)), colors, 0);

	TSQuery *inlineQuery = loadQuery(inlineGrammar);
	if (!inlineQuery)
		return colors;
	std::unique_ptr<TSParser, decltype(&ts_parser_delete)> inlineParser(ts_parser_new(), ts_parser_delete);
	if (!ts_parser_set_language(inlineParser.get(), inlineGrammar.language()))
		return colors;
	std::string scratch;
	InputState payload{&snap.text, &scratch};
	TSInput input{&payload, tsRead, TSInputEncodingUTF8, nullptr};
	std::vector<TSRange> ranges;

	// Each paragraph, heading, or cell is its own inline parsing scope.
	TSTreeCursor cursor = ts_tree_cursor_new(ts_tree_root_node(blocks));
	bool next = true;
	while (next && (!canceled || !canceled()))
	{
		const TSNode node = ts_tree_cursor_current_node(&cursor);
		const std::string_view type = ts_node_type(node);
		if (type == "inline" || type == "pipe_table_cell")
		{
			ranges.clear();
			TSRange tail{ts_node_start_point(node), ts_node_end_point(node),
						 ts_node_start_byte(node), ts_node_end_byte(node)};
			// Keep the source coordinates, but skip the block's continuation markers.
			for (uint32_t i = 0; i < ts_node_named_child_count(node); ++i)
			{
				const TSNode child = ts_node_named_child(node, i);
				const uint32_t end = ts_node_start_byte(child);
				if (tail.start_byte < end)
					ranges.push_back({tail.start_point, ts_node_start_point(child), tail.start_byte, end});
				tail.start_byte = ts_node_end_byte(child);
				tail.start_point = ts_node_end_point(child);
			}
			if (tail.start_byte < tail.end_byte)
				ranges.push_back(tail);
			if (!ranges.empty() && ts_parser_set_included_ranges(
					inlineParser.get(), ranges.data(), static_cast<uint32_t>(ranges.size())))
			{
				TSTree *inlineTree = ts_parser_parse(inlineParser.get(), nullptr, input);
				if (inlineTree)
				{
					runQuery(inlineQuery, inlineTree, snap, ranges.front().start_byte,
							 ranges.back().end_byte, colors, 0, ranges);
					ts_tree_delete(inlineTree);
				}
			}
		}
		else if (ts_tree_cursor_goto_first_child(&cursor))
			continue;

		while (!ts_tree_cursor_goto_next_sibling(&cursor))
		{
			if (!ts_tree_cursor_goto_parent(&cursor))
			{
				next = false;
				break;
			}
		}
	}
	ts_tree_cursor_delete(&cursor);
	return colors;
}

void TreeSitter::queryWindowInto(TSQuery *query,
								 TSTree *tree,
								 const ParseSnapshot &snap,
								 int lineLo,
								 int lineHi,
								 std::vector<int> &outRows,
								 std::vector<LineColorSpans> &outSpans)
{
	if (!query || !tree || lineLo >= lineHi || snap.lineStarts.empty())
		return;
	const int nStarts = static_cast<int>(snap.lineStarts.size());
	lineLo = std::clamp(lineLo, 0, nStarts);
	lineHi = std::clamp(lineHi, lineLo, nStarts);
	if (lineLo >= lineHi)
		return;

	ColorRangeMap scratch(static_cast<size_t>(lineHi - lineLo));
	const uint32_t byteStart = snap.lineStarts[static_cast<size_t>(lineLo)];
	const uint32_t byteEnd = (lineHi < nStarts)
								 ? snap.lineStarts[static_cast<size_t>(lineHi)]
								 : static_cast<uint32_t>(snapSize(snap));
	runQuery(query, tree, snap, byteStart, byteEnd, scratch, lineLo);
	for (int r = lineLo; r < lineHi; ++r)
	{
		outRows.push_back(r);
		outSpans.push_back(std::move(scratch[static_cast<size_t>(r - lineLo)]));
	}
}

void TreeSitter::emitDirtyWindows(TSQuery *query,
								  TSTree *tree,
								  const ParseSnapshot &snap,
								  const std::vector<uint8_t> &dirtyLine,
								  std::vector<int> &outRows,
								  std::vector<LineColorSpans> &outSpans)
{
	const int n = static_cast<int>(dirtyLine.size());
	int i = 0;
	while (i < n)
	{
		if (!dirtyLine[static_cast<size_t>(i)])
		{
			++i;
			continue;
		}
		const int lo = i;
		while (i < n && dirtyLine[static_cast<size_t>(i)])
			++i;
		queryWindowInto(query, tree, snap, lo, i, outRows, outSpans);
	}
}

// ---------------------------------------------------------------------------
// Incremental tree + parse
// ---------------------------------------------------------------------------

bool TreeSitter::applyPendingEdits(const std::vector<PendingEdit> &edits)
{
	if (!tree || edits.empty())
		return false;

	for (const PendingEdit &pe : edits)
	{
		if (pe.oldEndByte < pe.startByte || pe.newEndByte < pe.startByte)
			return false;

		const TSPoint startPoint{static_cast<uint32_t>(std::max(0, pe.op.row)),
								 static_cast<uint32_t>(std::max(0, pe.op.column))};

		TSPoint oldEndPoint = startPoint;
		TSPoint newEndPoint = startPoint;
		if (pe.op.kind == OpKind::Insert)
		{
			newEndPoint = advancePoint(startPoint, pe.op.text);
		} else
		{
			if (!pe.removedBytes.empty())
				oldEndPoint = advancePoint(startPoint, pe.removedBytes);
			else if (pe.oldEndByte > pe.startByte)
				return false;
		}

		TSInputEdit edit{pe.startByte,
						 pe.oldEndByte,
						 pe.newEndByte,
						 startPoint,
						 oldEndPoint,
						 newEndPoint};
		ts_tree_edit(tree, &edit);
	}
	return true;
}

ParseResult TreeSitter::parse(ParseSnapshot &snapshot, uint64_t gen)
{
	// Build line index here (not on the UI thread for large async recolors).
	if (snapshot.lineStarts.empty())
	{
		snapshot.text.lineStarts(snapshot.lineStarts);
		if (snapshot.lineStarts.empty())
			snapshot.lineStarts.push_back(0);
	}

	ParseResult result;
	result.lineCount = snapshot.lineStarts.size();

	if (gen < lastCommittedGen)
		return result;

	const auto *grammar = findQuery(snapshot.languageId);
	if (!grammar)
	{
		// Unknown language: empty spans (paint uses default text color).
		result.kind = ParseKind::Full;
		result.fullColors.assign(result.lineCount, {});
		return result;
	}

	ts_parser_set_language(parser, grammar->language());

	std::vector<PendingEdit> pendingEdits = std::move(snapshot.pendingEdits);
	const bool hadPending = !pendingEdits.empty();

	if (treeFilePath != snapshot.path || treeLanguageId != snapshot.languageId)
	{
		ts_tree_delete(tree);
		tree = nullptr;
		treeDocBytes = 0;
		pendingEdits.clear();
	}

	if (tree)
	{
		bool ok = true;
		if (!pendingEdits.empty())
			ok = applyPendingEdits(pendingEdits);
		else if (treeDocBytes != snapshot.text.size())
			ok = false;

		if (!ok)
		{
			ts_tree_delete(tree);
			tree = nullptr;
			treeDocBytes = 0;
		}
	}

	TSTree *oldTree = tree; // may be null; parse consumes as old_tree

	InputState inputState{&snapshot.text, &inputScratch};
	TSInput input{};
	input.payload = &inputState;
	input.read = tsRead;
	input.encoding = TSInputEncodingUTF8;
	input.decode = nullptr;

	TSTree *newTree = ts_parser_parse(parser, oldTree, input);

	if (gen < lastCommittedGen)
	{
		ts_tree_delete(newTree);
		// oldTree still owned as tree if non-null
		return result;
	}

	// Changed ranges require old and new trees both alive.
	std::vector<uint8_t> dirty;
	bool tryPartial = false;
	if (oldTree && newTree && hadPending && !grammar->inlineQuery)
	{
		uint32_t rangeCount = 0;
		TSRange *ranges = ts_tree_get_changed_ranges(oldTree, newTree, &rangeCount);
		dirty.assign(result.lineCount, 0);
		if (ranges && rangeCount > 0)
		{
			for (uint32_t i = 0; i < rangeCount; ++i)
				markDirtyLines(snapshot, ranges[i].start_byte, ranges[i].end_byte, dirty);
		}
		if (ranges)
			std::free(ranges);

		// Also mark lines touched by the edits (structure may not change).
		for (const PendingEdit &pe : pendingEdits)
		{
			const uint32_t a = pe.startByte;
			const uint32_t b = std::max(pe.oldEndByte, pe.newEndByte);
			// Insert: [start, newEnd). Delete: point at start still dirties the line.
			const uint32_t end = (b > a) ? b : (a + 1);
			markDirtyLines(snapshot, a, end, dirty);
		}

		size_t dirtyCount = 0;
		for (uint8_t d : dirty)
			dirtyCount += d ? 1 : 0;

		if (dirtyCount > 0 &&
			dirtyCount <=
				static_cast<size_t>(kPartialDirtyFraction * result.lineCount + 1))
			tryPartial = true;
	}

	// Commit new tree; free the previous one if distinct.
	if (oldTree && oldTree != newTree)
		ts_tree_delete(oldTree);
	tree = newTree;
	treeFilePath = snapshot.path;
	treeLanguageId = snapshot.languageId;
	treeDocBytes = snapshot.text.size();
	lastCommittedGen = gen;

	if (tryPartial)
	{
		TSQuery *query = loadQuery(*grammar);
		if (!query)
		{
			result.kind = ParseKind::Full;
			result.fullColors.assign(result.lineCount, {});
			return result;
		}
		emitDirtyWindows(
			query, tree, snapshot, dirty, result.dirtyRows, result.dirtySpans);
		result.kind = ParseKind::Partial;
		return result;
	}

	result.kind = ParseKind::TreeOnly;
	return result;
}

ParseResult TreeSitter::queryWindow(const ParseSnapshot &snapshot, int lineLo, int lineHi)
{
	ParseResult result;
	result.lineCount = snapshot.lineStarts.size();
	if (!tree || snapshot.lineStarts.empty())
		return result;

	const auto *grammar = findQuery(snapshot.languageId);
	TSQuery *query = grammar ? loadQuery(*grammar) : nullptr;
	if (!query)
	{
		result.kind = ParseKind::Full;
		result.fullColors.assign(result.lineCount, {});
		return result;
	}

	const int n = static_cast<int>(result.lineCount);
	lineLo = std::clamp(lineLo, 0, n);
	lineHi = std::clamp(lineHi, lineLo, n);
	queryWindowInto(
		query, tree, snapshot, lineLo, lineHi, result.dirtyRows, result.dirtySpans);
	result.kind = ParseKind::Partial;
	return result;
}

void TreeSitter::colorDocument(ParseSnapshot &snapshot,
							   uint64_t gen,
							   int chunkLines,
							   const std::function<bool()> &canceled,
							   const std::function<void(ParseResult &&)> &emit)
{
	std::lock_guard<std::mutex> lock(parserMutex);
	if (canceled && canceled())
		return;

	ParseResult built = parse(snapshot, gen);
	if ((canceled && canceled()) || built.kind == ParseKind::Failed)
		return;
	if (built.kind != ParseKind::TreeOnly)
	{
		emit(std::move(built));
		return;
	}

	const auto *grammar = findQuery(snapshot.languageId);
	if (tree && grammar && grammar->inlineQuery)
	{
		built.kind = ParseKind::Full;
		built.fullColors =
			colorMarkdown(loadQuery(*grammar), *grammar->inlineQuery, tree, snapshot, canceled);
		if (!canceled || !canceled())
			emit(std::move(built));
		return;
	}

	const int n = static_cast<int>(snapshot.lineStarts.size());
	const int chunk = std::max(1, chunkLines);
	for (int lo = 0; lo < n;)
	{
		if (canceled && canceled())
			return;
		const int hi = std::min(n, lo + chunk);
		emit(queryWindow(snapshot, lo, hi));
		lo = hi;
	}
}

ParseResult TreeSitter::queryPrefix(const ParseSnapshot &src, int maxLines)
{
	ParseResult result;
	const int docLines = std::max(1, src.text.lineCount());
	result.lineCount = static_cast<size_t>(docLines);
	if (maxLines <= 0 || src.text.size() == 0)
	{
		result.kind = ParseKind::Partial;
		return result;
	}

	const auto *grammar = findQuery(src.languageId);
	if (!grammar)
	{
		result.kind = ParseKind::Full;
		result.fullColors.assign(result.lineCount, {});
		return result;
	}

	// Bounded copy — do not walk the whole rope.
	constexpr size_t kMaxPrefixBytes = 64 * 1024;
	const size_t cap = std::min(src.text.size(), kMaxPrefixBytes);
	std::string buf(cap, '\0');
	if (cap)
		src.text.copyBytes(0, cap, buf.data());

	const std::string_view sep = src.lineEnding.empty()
									 ? std::string_view("\n")
									 : std::string_view(src.lineEnding);

	ParseSnapshot snap;
	snap.text = src.text;
	snap.lineEnding = src.lineEnding.empty() ? std::string("\n") : src.lineEnding;
	snap.languageId = src.languageId;
	snap.lineStarts.push_back(0);
	size_t pos = 0;
	while (static_cast<int>(snap.lineStarts.size()) < maxLines && pos < cap)
	{
		const size_t at = buf.find(sep, pos);
		if (at == std::string::npos)
			break;
		pos = at + sep.size();
		snap.lineStarts.push_back(static_cast<uint32_t>(pos));
	}

	uint32_t prefixEnd = static_cast<uint32_t>(cap);
	if (static_cast<int>(snap.lineStarts.size()) >= maxLines)
	{
		const size_t last = snap.lineStarts[static_cast<size_t>(maxLines - 1)];
		const size_t at = buf.find(sep, last);
		prefixEnd = at == std::string::npos ? static_cast<uint32_t>(cap)
											: static_cast<uint32_t>(at + sep.size());
	}
	snap.byteLimit = prefixEnd;

	const int found = static_cast<int>(snap.lineStarts.size());
	if (found <= 0)
	{
		result.kind = ParseKind::Partial;
		return result;
	}

	TSQuery *query = loadQuery(*grammar);
	if (!query)
	{
		result.kind = ParseKind::Partial;
		return result;
	}

	TSParser *tmp = ts_parser_new();
	ts_parser_set_language(tmp, grammar->language());
	TSTree *tmpTree = ts_parser_parse_string(
		tmp, nullptr, buf.data(), static_cast<uint32_t>(prefixEnd));

	if (tmpTree && grammar->inlineQuery)
	{
		result.dirtySpans = colorMarkdown(query, *grammar->inlineQuery, tmpTree, snap);
		for (int row = 0; row < found; ++row)
			result.dirtyRows.push_back(row);
	}
	else if (tmpTree)
		queryWindowInto(
			query, tmpTree, snap, 0, found, result.dirtyRows, result.dirtySpans);

	ts_tree_delete(tmpTree);
	ts_parser_delete(tmp);

	result.kind = ParseKind::Partial;
	return result;
}

ColorRangeMap TreeSitter::highlightSnippet(const std::string &languageId,
										   const std::string &text)
{
	// Hover fences are tiny; 32 entries cover every block of a few tooltips.
	constexpr size_t kSnippetCacheLimit = 32;

	ColorRangeMap out;
	if (text.empty())
		return out;

	// Hover tooltips re-render every frame; parse once per (language, snippet)
	// instead of per frame. Small bounded cache — hover fences are tiny.
	static std::mutex cacheMutex;
	static std::map<std::pair<std::string, std::string>, ColorRangeMap> cache;
	const std::pair<std::string, std::string> key(languageId, text);
	{
		std::lock_guard<std::mutex> lock(cacheMutex);
		const auto it = cache.find(key);
		if (it != cache.end())
			return it->second;
	}

	EditorState tmp;
	tmp.setFromString(text);

	ParseSnapshot snap;
	snap.text = tmp.snapshot();
	snap.lineEnding = tmp.lineEnding;
	snap.languageId = languageId;
	tmp.lineStarts(snap.lineStarts);

	TreeSitter engine;
	const int lines = std::max(1, tmp.lineCount());
	ParseResult r = engine.queryPrefix(snap, lines);
	out.assign(static_cast<size_t>(lines), {});
	if (r.kind == ParseKind::Full && r.fullColors.size() == out.size())
		out = std::move(r.fullColors);
	else
		for (size_t i = 0; i < r.dirtyRows.size() && i < r.dirtySpans.size(); ++i)
		{
			const int row = r.dirtyRows[i];
			if (row >= 0 && row < lines)
				out[static_cast<size_t>(row)] = std::move(r.dirtySpans[i]);
		}

	{
		std::lock_guard<std::mutex> lock(cacheMutex);
		// Bounded; evict the oldest entry rather than flushing everything so a
		// long-lived tooltip does not re-parse its fences on cache churn.
		if (cache.size() >= kSnippetCacheLimit)
			cache.erase(cache.begin()); // std::map iterates in key order
		cache.emplace(key, out);
	}
	return out;
}

TSQuery *TreeSitter::loadQuery(const Query &grammar)
{
	const QueryKey key{grammar.fileName, queryDirectory};

	std::promise<TSQuery *> compiled;
	std::shared_future<TSQuery *> waiter;
	bool owner = false;
	{
		std::lock_guard<std::mutex> lock(gQueryMu);
		if (auto it = gQueryCache.find(key); it != gQueryCache.end())
			return it->second;
		if (auto it = gQueryInflight.find(key); it != gQueryInflight.end())
			waiter = it->second;
		else
		{
			waiter = compiled.get_future().share();
			gQueryInflight[key] = waiter;
			owner = true;
		}
	}
	if (!owner)
		return waiter.get();

	// ts_query_new is seconds on cpp/jsx. queryReady() is called from the UI
	// thread and must not wait on this lock.
	TSQuery *query = nullptr;
	try
	{
		std::string overrideSource;
		std::string_view text = grammar.source;
		if (!queryDirectory.empty())
		{
			text = {};
			std::ifstream file(queryDirectory / grammar.fileName);
			if (file)
			{
				overrideSource.assign(std::istreambuf_iterator<char>(file), {});
				text = overrideSource;
			}
		}
		if (text.data())
		{
			uint32_t errorOffset = 0;
			TSQueryError errorType{};
			query = ts_query_new(
				grammar.language(), text.data(), text.size(), &errorOffset, &errorType);
			if (!query)
				std::cerr << "Query error (" << errorType << ") in " << grammar.fileName
						  << " at offset " << errorOffset << "\n";
		}
	} catch (const std::exception &)
	{
		query = nullptr;
	}

	{
		std::lock_guard<std::mutex> lock(gQueryMu);
		if (query)
			gQueryCache[key] = query;
		gQueryInflight.erase(key);
	}
	compiled.set_value(query);
	return query;
}

bool TreeSitter::queryReady(const std::string &languageId) const
{
	const auto *grammar = findQuery(languageId);
	if (!grammar)
		return true;
	const QueryKey key{grammar->fileName, queryDirectory};
	std::lock_guard<std::mutex> lock(gQueryMu);
	return gQueryCache.count(key) != 0 &&
		   (!grammar->inlineQuery ||
			gQueryCache.count({grammar->inlineQuery->fileName, queryDirectory}) != 0);
}
