// "Arrange" in the canvas: a layered layout. Columns follow the signal and the slot numbers (no cable ever runs backwards), the
// order inside a column follows the neighbours (barycentre sweeps) to keep cables short and crossings few, macros stand just left
// of what they drive, unused nodes at the bottom. Several variants are tried and the best for the visible area wins; the default
// layout is one of them, so the result never has more crossings than that. Whole canvas units and a fixed order: the same patch
// and area give the same layout on every machine.
#include "sqn/graph.h"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace sqn {

namespace {

constexpr float kGapY = 24.0f;    // between two nodes of a column: two free lanes for cables
constexpr float kMargin = 24.0f;  // around the picture when it is fitted (CanvasView::zoomToRect)
constexpr float kTop = 8.0f;
constexpr float kPassH = 6.0f;  // the free place a passing cable keeps in a column it skips

struct Variant {
    bool chain;        // every slot gets a column of its own (else slots that do not depend on each other share one)
    bool macroColumn;  // macros in narrow columns of their own (else below the nodes of the column left of their target)
    float gapX;
    bool keepClear;    // a signal cable that skips columns keeps a free place in each of them, so that no macro stands in its way
};

struct Item {
    int node = 0;  // index into Graph::nodes
    int column = 0;
    float w = 0, h = 0, x = 0, y = 0;
};

struct Layout {
    std::vector<Point2> pos;  // per graph node (effects: computed)
};

struct Link { int from, to; float fromDy, toDy; };  // node indices and the height of the two ports on their nodes

int indexOf(const Graph& g, const PortRef& p) {
    for (size_t i = 0; i < g.nodes.size(); ++i)
        if (g.nodes[i].kind == p.kind && g.nodes[i].id == p.id) return static_cast<int>(i);
    return -1;
}

// Columns: an edge goes at least one column to the right; a slot never stands left of a slot with a lower number.
std::vector<int> columns(const Document& d, const Graph& g, const std::vector<Link>& links, const std::vector<bool>& core, const Variant& v) {
    std::vector<int> col(g.nodes.size(), 0);
    std::vector<int> slotNode;
    for (const SlotDoc& s : d.slots) slotNode.push_back(indexOf(g, {CanvasKind::Slot, s.id, PortFn::Out}));
    for (size_t pass = 0; pass <= g.nodes.size() + 1; ++pass) {
        bool moved = false;
        auto atLeast = [&](int node, int c) {
            if (col[static_cast<size_t>(node)] < c) col[static_cast<size_t>(node)] = c, moved = true;
        };
        for (const Link& l : links)
            if (core[static_cast<size_t>(l.from)] && core[static_cast<size_t>(l.to)]) atLeast(l.to, col[static_cast<size_t>(l.from)] + 1);
        for (size_t i = 1; i < slotNode.size(); ++i) atLeast(slotNode[i], col[static_cast<size_t>(slotNode[i - 1])] + (v.chain ? 1 : 0));
        if (!moved) break;
    }
    int last = 0;
    for (size_t i = 0; i < g.nodes.size(); ++i)
        if (core[i] && g.nodes[i].kind != CanvasKind::Output) last = std::max(last, col[i]);
    for (size_t i = 0; i < g.nodes.size(); ++i)
        if (g.nodes[i].kind == CanvasKind::Output) col[i] = last + 1;
    return col;
}

// Puts the items of one column, in their order, as close to the wished heights as they can be without overlapping (the pool
// adjacent violators method).
void settle(std::vector<Item*>& column, const std::vector<float>& wish) {
    struct Block { float sum; int count; size_t first; };
    std::vector<Block> blocks;
    std::vector<float> offset(column.size(), 0.0f);
    for (size_t i = 1; i < column.size(); ++i) offset[i] = offset[i - 1] + column[i - 1]->h + (column[i - 1]->h < kSlotH * 0.5f && column[i]->h < kSlotH * 0.5f && column[i - 1]->h != kPassH && column[i]->h != kPassH ? 8.0f : kGapY);
    for (size_t i = 0; i < column.size(); ++i) {
        blocks.push_back({wish[i] - offset[i], 1, i});
        while (blocks.size() > 1) {
            const Block& b = blocks.back();
            Block& a = blocks[blocks.size() - 2];
            if (a.sum / static_cast<float>(a.count) <= b.sum / static_cast<float>(b.count)) break;
            a.sum += b.sum, a.count += b.count;
            blocks.pop_back();
        }
    }
    for (size_t b = 0; b < blocks.size(); ++b) {
        const size_t end = b + 1 < blocks.size() ? blocks[b + 1].first : column.size();
        for (size_t i = blocks[b].first; i < end; ++i) column[i]->y = blocks[b].sum / static_cast<float>(blocks[b].count) + offset[i];
    }
}

Layout layered(const Document& d, const Graph& g, const std::vector<Link>& links, const Variant& v) {
    const size_t n = g.nodes.size();
    std::vector<bool> linked(n, false), core(n, false), macro(n, false), effect(n, false);
    for (const Link& l : links) linked[static_cast<size_t>(l.from)] = linked[static_cast<size_t>(l.to)] = true;
    for (size_t i = 0; i < n; ++i) {
        const CanvasKind k = g.nodes[i].kind;
        effect[i] = k == CanvasKind::Effect;
        macro[i] = k == CanvasKind::Macro && linked[i];
        core[i] = k == CanvasKind::Slot || k == CanvasKind::Output || ((k == CanvasKind::Morph || k == CanvasKind::Xy) && linked[i]);
    }
    std::vector<int> col = columns(d, g, links, core, v);
    int outColumn = 0;
    for (size_t i = 0; i < n; ++i)
        if (g.nodes[i].kind == CanvasKind::Output) outColumn = col[i];
    // Columns are doubled, so that a macro column fits between two of them.
    for (size_t i = 0; i < n; ++i)
        col[i] = effect[i] ? 2 * (outColumn + 1) : 2 * col[i];
    for (size_t i = 0; i < n; ++i) {
        if (!macro[i]) continue;
        int target = 2 * (outColumn + 1);
        for (const Link& l : links)
            if (l.from == static_cast<int>(i)) target = std::min(target, col[static_cast<size_t>(l.to)]);
        col[i] = target - (v.macroColumn ? 1 : 2);
    }

    std::vector<Item> items;
    for (size_t i = 0; i < n; ++i) {
        if (!core[i] && !macro[i] && !effect[i]) continue;
        Item it;
        it.node = static_cast<int>(i), it.column = col[i];
        nodeSize(g.nodes[i], it.w, it.h);
        items.push_back(it);
    }
    // The places kept free are items too (node numbers from n on), linked like a chain from the source to the target.
    std::vector<Link> chain = links;
    int nodes = static_cast<int>(n);
    if (v.keepClear) {
        std::vector<int> columnsUsed;
        for (const Item& it : items) columnsUsed.push_back(it.column);
        std::sort(columnsUsed.begin(), columnsUsed.end());
        columnsUsed.erase(std::unique(columnsUsed.begin(), columnsUsed.end()), columnsUsed.end());
        chain.clear();
        for (const Link& l : links) {
            Link rest = l;
            if (g.nodes[static_cast<size_t>(l.from)].kind != CanvasKind::Macro && !effect[static_cast<size_t>(l.to)])
                for (int c : columnsUsed) {
                    if (c <= col[static_cast<size_t>(l.from)] || c >= col[static_cast<size_t>(l.to)]) continue;
                    Item it;
                    it.node = nodes, it.column = c, it.w = 0.0f, it.h = kPassH;
                    items.push_back(it);
                    chain.push_back({rest.from, nodes, rest.fromDy, kPassH * 0.5f});
                    rest.from = nodes, rest.fromDy = kPassH * 0.5f;
                    ++nodes;
                }
            chain.push_back(rest);
        }
    }
    std::vector<int> used;
    for (const Item& it : items) used.push_back(it.column);
    std::sort(used.begin(), used.end());
    used.erase(std::unique(used.begin(), used.end()), used.end());
    std::vector<std::vector<Item*>> cols(used.size());
    for (Item& it : items) cols[static_cast<size_t>(std::lower_bound(used.begin(), used.end(), it.column) - used.begin())].push_back(&it);
    std::vector<Item*> of(static_cast<size_t>(nodes), nullptr);
    auto isMacro = [&](const Item* it) { return it->node < static_cast<int>(n) && macro[static_cast<size_t>(it->node)]; };
    for (Item& it : items) of[static_cast<size_t>(it.node)] = &it;

    // Start: the order of the graph (slots by number), macros below. Then every node moves towards the ports it is connected to.
    for (auto& c : cols) {
        std::stable_sort(c.begin(), c.end(), [&](const Item* a, const Item* b) { return isMacro(a) < isMacro(b); });
        float y = 0.0f;
        for (Item* it : c) it->y = y, y += it->h + kGapY;
    }
    for (int sweep = 0; sweep < 8; ++sweep) {
        for (size_t step = 0; step < cols.size(); ++step) {
            auto& c = cols[sweep % 2 == 0 ? step : cols.size() - 1 - step];
            std::vector<std::pair<float, Item*>> wished;
            for (Item* it : c) {
                float sum = 0.0f;
                int count = 0;
                for (const Link& l : chain) {
                    if (l.from == it->node && of[static_cast<size_t>(l.to)]) sum += of[static_cast<size_t>(l.to)]->y + l.toDy - l.fromDy, ++count;
                    if (l.to == it->node && of[static_cast<size_t>(l.from)]) sum += of[static_cast<size_t>(l.from)]->y + l.fromDy - l.toDy, ++count;
                }
                wished.push_back({count > 0 ? sum / static_cast<float>(count) : it->y, it});
            }
            const bool effects = std::any_of(c.begin(), c.end(), [&](const Item* it) { return it->node < static_cast<int>(n) && effect[static_cast<size_t>(it->node)]; });
            if (!effects)  // effects keep their order
                std::stable_sort(wished.begin(), wished.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            std::vector<float> wish;
            c.clear();
            for (auto& [y, it] : wished) wish.push_back(y), c.push_back(it);
            settle(c, wish);
        }
    }

    Layout out;
    out.pos.assign(n, {});
    float x = 0.0f, top = 0.0f, bottom = 0.0f, right = 0.0f;
    bool first = true;
    auto real = [&](const Item& it) { return it.node < static_cast<int>(n); };
    for (const Item& it : items)
        if (!real(it) || !effect[static_cast<size_t>(it.node)]) top = first ? it.y : std::min(top, it.y), first = false;
    for (size_t c = 0; c < cols.size(); ++c) {
        float width = 0.0f;
        bool effects = false;
        for (const Item* it : cols[c]) width = std::max(width, it->w), effects = effects || (real(*it) && effect[static_cast<size_t>(it->node)]);
        if (effects) break;  // they place themselves behind the output
        for (Item* it : cols[c]) {
            if (!real(*it)) continue;
            const size_t i = static_cast<size_t>(it->node);
            it->x = x + (macro[i] ? width - it->w : (width - it->w) * 0.5f);  // a macro stands on the side of what it drives
            it->y = it->y - top + kTop;
            out.pos[i] = {std::round(it->x), std::round(it->y)};
            bottom = std::max(bottom, out.pos[i].y + it->h);
            right = std::max(right, out.pos[i].x + it->w);
        }
        if (width > 0.0f) x += width + (width <= kMacroW ? v.gapX * 0.75f : v.gapX);
    }
    // What nothing is connected to, in a row (or rows) at the bottom.
    float lx = 0.0f, ly = bottom + kGapY, rowH = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        if (core[i] || macro[i] || effect[i]) continue;
        float w, h;
        nodeSize(g.nodes[i], w, h);
        if (lx > 0.0f && lx + w > std::max(right, 440.0f)) lx = 0.0f, ly += rowH + 10.0f, rowH = 0.0f;
        out.pos[i] = {lx, std::round(ly)};
        lx += w + 8.0f;
        rowH = std::max(rowH, h);
    }
    return out;
}

// The stored positions of `layout` in a copy of the document.
Document placed(const Document& d, const Graph& g, const Layout& layout) {
    Document next = d;
    for (size_t i = 0; i < g.nodes.size(); ++i)
        if (g.nodes[i].kind != CanvasKind::Effect) next.setCanvasPos(g.nodes[i].kind, g.nodes[i].id, layout.pos[i].x, layout.pos[i].y);
    return next;
}

std::vector<Box> boxesOfDocument(const Document& d, const Graph& g) {
    std::vector<Box> boxes;
    for (const GraphNode& node : g.nodes) {
        const Point2 p = node.kind == CanvasKind::Effect ? effectNodePos(d, g, node.id) : nodePos(d, node.kind, node.id);
        float w, h;
        nodeSize(node, w, h);
        boxes.push_back({p.x, p.y, w, h});
    }
    return boxes;
}

}  // namespace

LayoutScore scoreLayout(const Document& d, float areaW, float areaH) {
    const Graph g = buildGraph(d);
    const std::vector<Box> boxes = boxesOfDocument(d, g);
    const std::vector<Cable> cables = routeCables(g, boxes);
    LayoutScore s;
    for (size_t i = 0; i < boxes.size(); ++i)
        for (size_t j = i + 1; j < boxes.size(); ++j)
            if (boxes[i].x < boxes[j].x + boxes[j].w && boxes[j].x < boxes[i].x + boxes[i].w && boxes[i].y < boxes[j].y + boxes[j].h && boxes[j].y < boxes[i].y + boxes[i].h)
                ++s.overlaps;
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool first = true;
    auto take = [&](float x, float y) {
        x0 = first ? x : std::min(x0, x), y0 = first ? y : std::min(y0, y), x1 = first ? x : std::max(x1, x), y1 = first ? y : std::max(y1, y);
        first = false;
    };
    for (const Box& b : boxes) take(b.x, b.y), take(b.x + b.w, b.y + b.h);
    for (size_t i = 0; i < cables.size(); ++i) {
        for (const Box& b : boxes)
            if (runsThrough(cables[i].line, b)) {
                ++s.throughNodes;
                break;
            }
        for (size_t p = 0; p < cables[i].line.size(); ++p) {
            take(cables[i].line[p].x, cables[i].line[p].y);
            if (p > 0) s.length += std::hypot(cables[i].line[p].x - cables[i].line[p - 1].x, cables[i].line[p].y - cables[i].line[p - 1].y);
        }
        if (g.edges[i].from.kind != CanvasKind::Macro) {
            s.detours += cables[i].routed ? 1 : 0;
            const PortRef& to = g.edges[i].to;
            const int a = indexOf(g, g.edges[i].from), b = indexOf(g, to);
            if (a >= 0 && b >= 0 && boxes[static_cast<size_t>(b)].x <= boxes[static_cast<size_t>(a)].x) ++s.backward;
        }
    }
    s.crossings = crossingCount(g, cables);
    if (x1 > x0 && y1 > y0) s.zoom = std::max(0.0f, std::min((areaW - 2 * kMargin) / (x1 - x0), (areaH - 2 * kMargin) / (y1 - y0)));
    return s;
}

std::vector<SetNodePos> arrangeCanvas(const Document& d, float areaW, float areaH) {
    Graph g = buildGraph(d);
    for (GraphNode& node : g.nodes) node.curve = node.kind == CanvasKind::Slot;  // the arranged layout leaves room for every curve
    std::vector<Link> links;
    {
        std::vector<Box> local;
        for (const GraphNode& node : g.nodes) {
            float w, h;
            nodeSize(node, w, h);
            local.push_back({0, 0, w, h});
        }
        for (const GraphEdge& e : g.edges) {
            const int a = indexOf(g, e.from), b = indexOf(g, e.to);
            if (a < 0 || b < 0) continue;
            links.push_back({a, b, portPoint(g.nodes[static_cast<size_t>(a)], local[static_cast<size_t>(a)], e.from).y,
                             portPoint(g.nodes[static_cast<size_t>(b)], local[static_cast<size_t>(b)], e.to).y});
        }
    }
    Layout usual;
    {
        Document plain = d;
        plain.canvas.clear();
        for (const GraphNode& node : g.nodes) usual.pos.push_back(node.kind == CanvasKind::Effect ? Point2{} : defaultNodePos(plain, node.kind, node.id));
    }
    std::vector<Layout> candidates{usual};
    for (bool chain : {false, true})
        for (bool macroColumn : {false, true})
            for (float gapX : {44.0f, 60.0f})
                for (bool keepClear : {false, true}) candidates.push_back(layered(d, g, links, {chain, macroColumn, gapX, keepClear}));

    // Clean first, then all of it in view, then as large as the area allows (above 1.25 "show all" does not zoom anyway), then few
    // crossings and a signal path that runs straight, then short cables.
    using Key = std::tuple<int, int, int, int, int, long>;
    Key best{};
    size_t pick = 0;
    int usualCrossings = 0;
    for (size_t i = 0; i < candidates.size(); ++i) {
        const LayoutScore s = scoreLayout(placed(d, g, candidates[i]), areaW, areaH);
        if (i == 0) usualCrossings = s.crossings;
        const Key key{s.overlaps + s.throughNodes + s.backward, s.crossings > usualCrossings ? 1 : 0, s.zoom < kMinFitZoom ? 1 : 0,
                      -static_cast<int>(std::min(s.zoom, 1.25f) * 16.0f), s.crossings + s.detours, std::lround(s.length)};
        if (i == 0 || key < best) best = key, pick = i;
    }

    std::vector<SetNodePos> changes;
    for (size_t i = 0; i < g.nodes.size(); ++i) {
        const GraphNode& node = g.nodes[i];
        if (node.kind == CanvasKind::Effect) continue;
        const Point2 p = candidates[pick].pos[i];
        const CanvasPos* old = d.canvasPos(node.kind, node.id);
        if (!old || old->x != p.x || old->y != p.y) changes.push_back({node.kind, node.id, p.x, p.y, false});
    }
    return changes;
}

}  // namespace sqn
