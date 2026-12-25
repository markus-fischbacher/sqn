// Where the cables of the canvas run. A cable keeps the plain curve while nothing is in its way. Otherwise it goes around the
// nodes on a grid of free lanes (the edges of the nodes, a little away from them): the shortest way with few bends that does not
// use the lane of another source, found with A*. All in whole canvas units, so every machine finds the same way.
#include "sqn/graph.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <queue>

namespace sqn {

namespace {

constexpr int kStub = 3;    // a cable leaves a port this far before it may turn (the macro row leaves 6 between two nodes)
constexpr int kLane = 10;   // the second lane beside a node
constexpr int kBend = 24;   // a bend costs like this many units of length
constexpr int kCross = 16;  // crossing a cable of another source

struct IBox { int x0, y0, x1, y1; };

int whole(float v) { return static_cast<int>(std::lround(v)); }

bool segmentInside(Point2 a, Point2 b, float x0, float y0, float x1, float y1) {
    // Liang-Barsky against the open box.
    float t0 = 0.0f, t1 = 1.0f;
    const float dx = b.x - a.x, dy = b.y - a.y;
    const float p[4] = {-dx, dx, -dy, dy}, q[4] = {a.x - x0, x1 - a.x, a.y - y0, y1 - a.y};
    for (int i = 0; i < 4; ++i) {
        if (p[i] == 0.0f) {
            if (q[i] <= 0.0f) return false;
            continue;
        }
        const float t = q[i] / p[i];
        if (p[i] < 0.0f) t0 = std::max(t0, t);
        else t1 = std::min(t1, t);
        if (t0 >= t1) return false;
    }
    return true;
}

class Router {
public:
    Router(const std::vector<Box>& boxes, const std::vector<std::pair<Point2, Point2>>& ends) {
        for (const Box& b : boxes) {
            blocks_.push_back({whole(b.x) - kStub, whole(b.y) - kStub, whole(b.x + b.w) + kStub, whole(b.y + b.h) + kStub});
            const IBox& k = blocks_.back();
            for (int x : {k.x0, k.x0 - kLane, k.x1, k.x1 + kLane}) xs_.push_back(x);
            for (int y : {k.y0, k.y0 - kLane, k.y1, k.y1 + kLane}) ys_.push_back(y);
        }
        for (const auto& [from, to] : ends) {
            xs_.push_back(whole(from.x) + kStub);
            ys_.push_back(whole(from.y));
            xs_.push_back(whole(to.x) - kStub);
            ys_.push_back(whole(to.y));
        }
        unique(xs_);
        unique(ys_);
        const size_t n = xs_.size() * ys_.size();
        right_.assign(n, 0);
        down_.assign(n, 0);
        for (const IBox& k : blocks_) {
            // A lane on the edge of a block is free; inside it is not.
            const int fromX = first(xs_, k.x0), toX = first(xs_, k.x1), fromY = first(ys_, k.y0), toY = first(ys_, k.y1);
            for (int y = fromY + 1; y < toY; ++y)
                for (int x = fromX; x < toX; ++x) right_[at(x, y)] = kBlocked;
            for (int x = fromX + 1; x < toX; ++x)
                for (int y = fromY; y < toY; ++y) down_[at(x, y)] = kBlocked;
        }
    }

    // The way from just behind the output port to just before the input port, moving right at both ends. Empty if there is none.
    std::vector<Point2> find(Point2 from, Point2 to, int source) {
        const int sx = first(xs_, whole(from.x) + kStub), sy = first(ys_, whole(from.y));
        const int tx = first(xs_, whole(to.x) - kStub), ty = first(ys_, whole(to.y));
        const int w = static_cast<int>(xs_.size()), h = static_cast<int>(ys_.size());
        static constexpr int kDx[4] = {1, 0, -1, 0}, kDy[4] = {0, 1, 0, -1};
        const size_t states = static_cast<size_t>(w) * static_cast<size_t>(h) * 4;
        std::vector<int> cost(states, kBlocked), came(states, -1);
        using Item = std::pair<int, int>;  // estimate, state (the state breaks ties: deterministic)
        std::priority_queue<Item, std::vector<Item>, std::greater<Item>> open;
        auto rest = [&](int x, int y) { return std::abs(xs_[static_cast<size_t>(x)] - xs_[static_cast<size_t>(tx)]) + std::abs(ys_[static_cast<size_t>(y)] - ys_[static_cast<size_t>(ty)]); };
        const int start = state(sx, sy, 0);
        cost[static_cast<size_t>(start)] = 0;
        open.push({rest(sx, sy), start});
        int found = -1;
        while (!open.empty()) {
            const auto [estimate, s] = open.top();
            open.pop();
            const int dir = s % 4, x = (s / 4) % w, y = (s / 4) / w;
            if (estimate > cost[static_cast<size_t>(s)] + rest(x, y)) continue;
            if (x == tx && y == ty && dir == 0) {
                found = s;
                break;
            }
            for (int d = 0; d < 4; ++d) {
                if (d == (dir + 2) % 4) continue;
                const int nx = x + kDx[d], ny = y + kDy[d];
                if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
                const size_t seg = d < 2 ? at(x, y) : at(nx, ny);  // a piece of lane is stored at its left or upper end
                const std::vector<int>& grid = d % 2 == 0 ? right_ : down_;
                if (grid[seg] == kBlocked) continue;
                const int length = std::abs(xs_[static_cast<size_t>(nx)] - xs_[static_cast<size_t>(x)]) + std::abs(ys_[static_cast<size_t>(ny)] - ys_[static_cast<size_t>(y)]);
                int step = length + (d != dir ? kBend : 0);
                if (grid[seg] != 0 && grid[seg] != source) step += 2 * length;                          // the lane of another cable
                const std::vector<int>& across = d % 2 == 0 ? down_ : right_;                           // a cable running the other way here
                if (across[at(nx, ny)] != 0 && across[at(nx, ny)] != kBlocked && across[at(nx, ny)] != source) step += kCross;
                const int next = state(nx, ny, d), total = cost[static_cast<size_t>(s)] + step;
                if (total < cost[static_cast<size_t>(next)]) {
                    cost[static_cast<size_t>(next)] = total;
                    came[static_cast<size_t>(next)] = s;
                    open.push({total + rest(nx, ny), next});
                }
            }
        }
        if (found < 0) return {};
        std::vector<int> path;
        for (int s = found; s >= 0; s = came[static_cast<size_t>(s)]) path.push_back(s);
        std::reverse(path.begin(), path.end());
        std::vector<Point2> corners{from};
        for (size_t i = 0; i < path.size(); ++i) {
            const int x = (path[i] / 4) % w, y = (path[i] / 4) / w;
            if (i + 1 < path.size()) {
                const int nx = (path[i + 1] / 4) % w, ny = (path[i + 1] / 4) / w;
                if (ny == y) right_[at(std::min(x, nx), y)] = source;
                else down_[at(x, std::min(y, ny))] = source;
                if (i > 0 && path[i + 1] % 4 == path[i] % 4) continue;  // straight on: no corner
            }
            corners.push_back({static_cast<float>(xs_[static_cast<size_t>(x)]), static_cast<float>(ys_[static_cast<size_t>(y)])});
        }
        corners.push_back(to);
        return corners;
    }

private:
    static constexpr int kBlocked = 1 << 30;
    static void unique(std::vector<int>& v) {
        std::sort(v.begin(), v.end());
        v.erase(std::unique(v.begin(), v.end()), v.end());
    }
    static int first(const std::vector<int>& v, int value) { return static_cast<int>(std::lower_bound(v.begin(), v.end(), value) - v.begin()); }
    size_t at(int x, int y) const { return static_cast<size_t>(y) * xs_.size() + static_cast<size_t>(x); }
    int state(int x, int y, int dir) const { return static_cast<int>(at(x, y)) * 4 + dir; }

    std::vector<IBox> blocks_;
    std::vector<int> xs_, ys_;
    std::vector<int> right_, down_;  // the piece of lane to the right of / below a crossing: 0 free, else the source that uses it
};

// The corners of a way, rounded off.
std::vector<Point2> rounded(const std::vector<Point2>& c) {
    constexpr float kRadius = 8.0f;
    std::vector<Point2> out{c.front()};
    for (size_t i = 1; i + 1 < c.size(); ++i) {
        const Point2 p = c[i], a = c[i - 1], b = c[i + 1];
        const float la = std::hypot(a.x - p.x, a.y - p.y), lb = std::hypot(b.x - p.x, b.y - p.y);
        if (la < 0.5f || lb < 0.5f) continue;
        const float r = std::min({kRadius, la * 0.5f, lb * 0.5f});
        const Point2 from{p.x + (a.x - p.x) * r / la, p.y + (a.y - p.y) * r / la}, to{p.x + (b.x - p.x) * r / lb, p.y + (b.y - p.y) * r / lb};
        for (int k = 0; k <= 6; ++k) {
            const float t = static_cast<float>(k) / 6.0f, u = 1.0f - t;
            out.push_back({u * u * from.x + 2 * u * t * p.x + t * t * to.x, u * u * from.y + 2 * u * t * p.y + t * t * to.y});
        }
    }
    out.push_back(c.back());
    return out;
}

}  // namespace

Point2 portPoint(const GraphNode& node, const Box& r, const PortRef& port) {
    const bool out = isOutputPort(port.fn);
    if (node.kind == CanvasKind::Macro) return {r.x + r.w, r.y + r.h * 0.5f};
    int n = 0, index = 0;
    for (const GraphPort& p : node.ports)
        if (isOutputPort(p.fn) == out) {
            if (p.fn == port.fn && p.param == port.param) index = n;
            ++n;
        }
    // A slot's ports sit where they always did: the curve and the name line come below them.
    const float top = r.y + kHeadH + 4.0f, bottom = node.kind == CanvasKind::Slot ? r.y + kSlotH - 16.0f : r.y + r.h - 6.0f;
    return {out ? r.x + r.w : r.x, top + (bottom - top) * (static_cast<float>(index) + 0.5f) / static_cast<float>(std::max(1, n))};
}

Cable curveCable(Point2 from, Point2 to) {
    const float dx = std::max(30.0f, std::fabs(to.x - from.x) * 0.5f);
    Cable c;
    constexpr int kPieces = 40;
    for (int i = 0; i <= kPieces; ++i) {
        const float t = static_cast<float>(i) / kPieces, u = 1.0f - t;
        const float a = u * u * u, b = 3 * u * u * t, e = 3 * u * t * t, f = t * t * t;
        c.line.push_back({a * from.x + b * (from.x + dx) + e * (to.x - dx) + f * to.x, a * from.y + b * from.y + e * to.y + f * to.y});
    }
    return c;
}

bool runsThrough(const std::vector<Point2>& line, const Box& box) {
    constexpr float kIn = 1.0f;  // a line that only grazes the edge is beside the node
    for (size_t i = 1; i < line.size(); ++i)
        if (segmentInside(line[i - 1], line[i], box.x + kIn, box.y + kIn, box.x + box.w - kIn, box.y + box.h - kIn)) return true;
    return false;
}

std::vector<Cable> routeCables(const Graph& graph, const std::vector<Box>& boxes) {
    std::vector<Cable> cables(graph.edges.size());
    if (boxes.size() != graph.nodes.size()) return cables;
    auto index = [&](const PortRef& p) {
        for (size_t i = 0; i < graph.nodes.size(); ++i)
            if (graph.nodes[i].kind == p.kind && graph.nodes[i].id == p.id) return static_cast<int>(i);
        return -1;
    };
    std::vector<std::pair<Point2, Point2>> ends(graph.edges.size());
    std::vector<int> source(graph.edges.size(), 0);
    std::vector<size_t> blocked;
    for (size_t i = 0; i < graph.edges.size(); ++i) {
        const GraphEdge& e = graph.edges[i];
        const int a = index(e.from), b = index(e.to);
        if (a < 0 || b < 0) continue;
        ends[i] = {portPoint(graph.nodes[static_cast<size_t>(a)], boxes[static_cast<size_t>(a)], e.from),
                   portPoint(graph.nodes[static_cast<size_t>(b)], boxes[static_cast<size_t>(b)], e.to)};
        source[i] = a * 2 + (e.from.fn == PortFn::XyPosOut ? 1 : 0) + 1;
        cables[i] = curveCable(ends[i].first, ends[i].second);
        for (const Box& box : boxes)
            if (runsThrough(cables[i].line, box)) {
                blocked.push_back(i);
                break;
            }
    }
    if (blocked.empty()) return cables;
    Router router(boxes, ends);
    for (size_t i : blocked) {
        const std::vector<Point2> way = router.find(ends[i].first, ends[i].second, source[i]);
        if (way.empty()) continue;  // nodes lie on top of each other: the plain curve stays
        cables[i].line = rounded(way);
        cables[i].routed = true;
    }
    return cables;
}

int crossingCount(const Graph& graph, const std::vector<Cable>& cables) {
    auto side = [](Point2 a, Point2 b, Point2 p) { return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x); };
    int count = 0;
    for (size_t i = 0; i < cables.size(); ++i)
        for (size_t j = i + 1; j < cables.size(); ++j) {
            const PortRef &a = graph.edges[i].from, &b = graph.edges[j].from, &c = graph.edges[i].to, &d = graph.edges[j].to;
            if ((a.kind == b.kind && a.id == b.id) || c == d) continue;  // they part from or meet at one place
            bool cross = false;
            for (size_t p = 1; p < cables[i].line.size() && !cross; ++p)
                for (size_t q = 1; q < cables[j].line.size() && !cross; ++q) {
                    const Point2 a0 = cables[i].line[p - 1], a1 = cables[i].line[p], b0 = cables[j].line[q - 1], b1 = cables[j].line[q];
                    cross = side(a0, a1, b0) * side(a0, a1, b1) < 0.0f && side(b0, b1, a0) * side(b0, b1, a1) < 0.0f;
                }
            count += cross ? 1 : 0;
        }
    return count;
}

}  // namespace sqn
