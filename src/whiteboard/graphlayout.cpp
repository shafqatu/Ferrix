#include "graphlayout.h"

#include <QSet>
#include <algorithm>
#include <cmath>
#include <functional>

namespace Wb::Layout
{
Direction directionFrom(const QString &word, Direction fallback)
{
    const QString w = word.trimmed().toUpper();
    if (w == "TD" || w == "TB") return Direction::TB;
    if (w == "BT") return Direction::BT;
    if (w == "LR") return Direction::LR;
    if (w == "RL") return Direction::RL;
    return fallback;
}

bool horizontal(Direction d) { return d == Direction::LR || d == Direction::RL; }

namespace
{
// The layered drawing's work grows much faster than the diagram (a long arrow gets a stand-in in
// every rank it crosses). Mermaid's readers stop well below these; past them a diagram is set out
// in plain rows, and past the stand-in budget long arrows join their ends directly for ordering
constexpr int kMaxNodes = 4000;
constexpr int kMaxEdges = 8000;
constexpr int kMaxStandIns = 200000;
constexpr int kMaxMinLength = 8;   // Mermaid's longest arrow

struct V {
    QString key;
    qreal along = 0, across = 0;   // size along the ranks' direction, and across it
    QString cluster;
    bool dummy = false;
    int rank = 0;
    qreal order = 0;
    qreal pos = 0;                 // across-axis centre
};
}

Result layered(const QList<Node> &nodesIn, const QList<Edge> &edgesIn, Direction dir, qreal rankGap, qreal nodeGap)
{
    Result out;
    const bool hz = horizontal(dir);
    QList<V> vs;
    QHash<QString, int> index;
    for (const Node &n : nodesIn) {
        if (index.contains(n.key)) continue;
        V v;
        v.key = n.key;
        v.along = hz ? n.size.width() : n.size.height();
        v.across = hz ? n.size.height() : n.size.width();
        v.cluster = n.cluster;
        index.insert(n.key, int(vs.size()));
        vs << v;
    }
    const int n0 = int(vs.size());
    if (n0 == 0) return out;

    // Too big to arrange: rows of boxes, no ranks or clusters
    if (n0 > kMaxNodes || edgesIn.size() > kMaxEdges) {
        const int perRow = int(std::ceil(std::sqrt(double(n0))));
        qreal along = 0;
        for (int i = 0; i < n0; i += perRow) {
            qreal across = 0, deepest = 0;
            for (int j = i; j < std::min(n0, i + perRow); ++j) {
                const V &v = vs[j];
                const QRectF box = hz ? QRectF(along, across, v.along, v.across) : QRectF(across, along, v.across, v.along);
                out.boxes.insert(v.key, box);
                out.bounds = out.bounds.isNull() ? box : out.bounds.united(box);
                across += v.across + nodeGap;
                deepest = std::max(deepest, v.along);
            }
            along += deepest + rankGap;
        }
        return out;
    }

    // Edges between known nodes, without self loops
    struct E { int a, b; int minLen; qreal labelAlong; };
    QList<E> es;
    for (const Edge &e : edgesIn) {
        const int a = index.value(e.from, -1), b = index.value(e.to, -1);
        if (a < 0 || b < 0 || a == b) continue;
        const qreal la = hz ? e.label.width() : e.label.height();
        es << E{a, b, std::clamp(e.minLength, 0, kMaxMinLength), la};
    }

    // ---- break cycles: depth-first, edges back to an open node are turned round ----
    {
        QList<QList<int>> outs(n0);
        for (int i = 0; i < es.size(); ++i) outs[es[i].a] << i;
        QList<int> state(n0, 0);   // 0 new, 1 open, 2 done
        std::function<void(int)> visit = [&](int v) {
            state[v] = 1;
            for (int ei : outs[v]) {
                E &e = es[ei];
                if (e.a != v) continue;
                if (state[e.b] == 1) std::swap(e.a, e.b);     // back edge: reverse it
                else if (state[e.b] == 0) visit(e.b);
            }
            state[v] = 2;
        };
        for (int v = 0; v < n0; ++v)
            if (state[v] == 0) visit(v);
    }

    // ---- ranks: longest path from the sources ----
    {
        QList<int> indeg(n0, 0);
        QList<QList<int>> outs(n0);
        for (const E &e : es) {
            outs[e.a] << int(&e - es.constData());
            ++indeg[e.b];
        }
        QList<int> queue;
        for (int v = 0; v < n0; ++v)
            if (indeg[v] == 0) queue << v;
        int head = 0;
        while (head < queue.size()) {
            const int v = queue[head++];
            for (int ei : outs[v]) {
                const E &e = es[ei];
                vs[e.b].rank = std::max(vs[e.b].rank, vs[v].rank + e.minLen);
                if (--indeg[e.b] == 0) queue << e.b;
            }
        }
        // Pull sources down next to what they feed (so a lone start isn't far above)
        for (int pass = 0; pass < 2; ++pass)
            for (int v = 0; v < n0; ++v) {
                int lowest = 1 << 30;
                bool hasIn = false;
                for (const E &e : es) {
                    if (e.b == v) hasIn = true;
                    if (e.a == v) lowest = std::min(lowest, vs[e.b].rank - e.minLen);
                }
                if (!hasIn && lowest < (1 << 30) && lowest > vs[v].rank) vs[v].rank = lowest;
            }
    }

    // ---- long edges get stand-ins in every rank they cross (for ordering) ----
    struct Link { int a, b; };
    QList<Link> links;
    int standIns = 0;
    for (const E &e : es) {
        const int span = vs[e.b].rank - vs[e.a].rank - 1;
        if (span > 0 && standIns + span > kMaxStandIns) {
            links << Link{e.a, e.b};   // past the budget: ordered by its ends alone
            continue;
        }
        standIns += std::max(0, span);
        int prev = e.a;
        for (int r = vs[e.a].rank + 1; r < vs[e.b].rank; ++r) {
            V d;
            d.dummy = true;
            d.rank = r;
            d.along = 0;
            d.across = 16;
            d.cluster = vs[e.a].cluster == vs[e.b].cluster ? vs[e.a].cluster : QString();
            vs << d;
            links << Link{prev, int(vs.size()) - 1};
            prev = int(vs.size()) - 1;
        }
        if (vs[e.b].rank > vs[e.a].rank) links << Link{prev, e.b};
    }

    int maxRank = 0;
    for (const V &v : vs) maxRank = std::max(maxRank, v.rank);
    QList<QList<int>> ranks(maxRank + 1);
    for (int i = 0; i < vs.size(); ++i) ranks[vs[i].rank] << i;
    for (auto &r : ranks)
        for (int i = 0; i < r.size(); ++i) vs[r[i]].order = i;

    QList<QList<int>> ups(vs.size()), downs(vs.size());
    for (const Link &l : links) {
        downs[l.a] << l.b;
        ups[l.b] << l.a;
    }

    // ---- order within ranks: barycentres, a few sweeps down and up ----
    auto sortRank = [&](QList<int> &r, const QList<QList<int>> &nb) {
        QHash<int, qreal> bary;
        for (int v : r) {
            const QList<int> &ns = nb[v];
            if (ns.isEmpty()) { bary[v] = vs[v].order; continue; }
            qreal s = 0;
            for (int u : ns) s += vs[u].order;
            bary[v] = s / ns.size();
        }
        // Members of a cluster stay together, placed at their average
        QHash<QString, qreal> clusterBary;
        QHash<QString, int> clusterCount;
        for (int v : r) {
            clusterBary[vs[v].cluster] += bary[v];
            clusterCount[vs[v].cluster] += 1;
        }
        std::stable_sort(r.begin(), r.end(), [&](int x, int y) {
            const QString &cx = vs[x].cluster, &cy = vs[y].cluster;
            const qreal kx = cx.isEmpty() ? bary[x] : clusterBary[cx] / clusterCount[cx];
            const qreal ky = cy.isEmpty() ? bary[y] : clusterBary[cy] / clusterCount[cy];
            if (std::abs(kx - ky) > 1e-9) return kx < ky;
            if (cx != cy) return cx < cy;
            return bary[x] < bary[y];
        });
        for (int i = 0; i < r.size(); ++i) vs[r[i]].order = i;
    };
    for (int sweep = 0; sweep < 8; ++sweep) {
        if (sweep % 2 == 0)
            for (int r = 1; r <= maxRank; ++r) sortRank(ranks[r], ups);
        else
            for (int r = maxRank - 1; r >= 0; --r) sortRank(ranks[r], downs);
    }

    // ---- positions across: packed, then pulled toward their neighbours ----
    auto minGap = [&](int a, int b) {
        qreal g = nodeGap;
        if (vs[a].dummy || vs[b].dummy) g = nodeGap * 0.5;
        if (vs[a].cluster != vs[b].cluster) g += 28;     // room for the cluster's rectangle
        return g;
    };
    for (auto &r : ranks) {
        qreal x = 0;
        for (int i = 0; i < r.size(); ++i) {
            V &v = vs[r[i]];
            if (i > 0) x += minGap(r[i - 1], r[i]);
            v.pos = x + v.across / 2;
            x += v.across;
        }
        const qreal mid = x / 2;
        for (int v : r) vs[v].pos -= mid;
    }
    auto place = [&](QList<int> &r, const QList<QList<int>> &nb) {
        // Wanted positions: the average of the neighbours
        QList<qreal> want;
        for (int v : r) {
            const QList<int> &ns = nb[v];
            if (ns.isEmpty()) { want << vs[v].pos; continue; }
            qreal s = 0;
            for (int u : ns) s += vs[u].pos;
            want << s / ns.size();
        }
        // Keep the order and the gaps: push left to right, then right to left, then average
        QList<qreal> lr = want, rl = want;
        for (int i = 1; i < r.size(); ++i) {
            const qreal lo = lr[i - 1] + vs[r[i - 1]].across / 2 + minGap(r[i - 1], r[i]) + vs[r[i]].across / 2;
            lr[i] = std::max(lr[i], lo);
        }
        for (int i = int(r.size()) - 2; i >= 0; --i) {
            const qreal hi = rl[i + 1] - vs[r[i + 1]].across / 2 - minGap(r[i], r[i + 1]) - vs[r[i]].across / 2;
            rl[i] = std::min(rl[i], hi);
        }
        for (int i = 0; i < r.size(); ++i) vs[r[i]].pos = (lr[i] + rl[i]) / 2;
        // Averaging can bring two too close: push apart once more
        for (int i = 1; i < r.size(); ++i) {
            const qreal lo = vs[r[i - 1]].pos + vs[r[i - 1]].across / 2 + minGap(r[i - 1], r[i]) + vs[r[i]].across / 2;
            if (vs[r[i]].pos < lo) vs[r[i]].pos = lo;
        }
    };
    for (int sweep = 0; sweep < 6; ++sweep) {
        if (sweep % 2 == 0)
            for (int r = 1; r <= maxRank; ++r) place(ranks[r], ups);
        else
            for (int r = maxRank - 1; r >= 0; --r) place(ranks[r], downs);
    }

    // ---- positions along: each rank as deep as its deepest box, labels make room ----
    QList<qreal> depth(maxRank + 1, 0), gapAfter(maxRank + 1, rankGap), start(maxRank + 1, 0);
    for (const V &v : vs) depth[v.rank] = std::max(depth[v.rank], v.along);
    for (const E &e : es)
        if (e.labelAlong > 0)
            for (int r = vs[e.a].rank; r < vs[e.b].rank && r <= maxRank; ++r) gapAfter[r] = std::max(gapAfter[r], e.labelAlong + 36);
    // Clusters in a rank need room for their titles
    for (int r = 0; r <= maxRank; ++r) {
        bool cl = false;
        for (int v : ranks[r]) cl = cl || !vs[v].cluster.isEmpty();
        if (cl && r > 0) gapAfter[r - 1] += 30;
    }
    qreal at = 0;
    for (int r = 0; r <= maxRank; ++r) {
        start[r] = at;
        at += depth[r] + gapAfter[r];
    }

    const qreal total = at - gapAfter[maxRank];
    for (int i = 0; i < n0; ++i) {
        const V &v = vs[i];
        qreal along = start[v.rank] + depth[v.rank] / 2;   // centred in its rank
        if (dir == Direction::BT || dir == Direction::RL) along = total - along;
        QRectF box;
        if (hz) box = QRectF(along - v.along / 2, v.pos - v.across / 2, v.along, v.across);
        else box = QRectF(v.pos - v.across / 2, along - v.along / 2, v.across, v.along);
        out.boxes.insert(v.key, box);
        out.bounds = out.bounds.isNull() ? box : out.bounds.united(box);
    }

    // ---- clusters: around their members (and around nested clusters) ----
    QHash<QString, QRectF> rects;
    for (int i = 0; i < n0; ++i) {
        QString c = vs[i].cluster;
        while (!c.isEmpty()) {
            const QRectF b = out.boxes.value(vs[i].key);
            rects[c] = rects.contains(c) ? rects[c].united(b) : b;
            const int slash = c.lastIndexOf('/');
            c = slash < 0 ? QString() : c.left(slash);
        }
    }
    // Deeper clusters first get their padding, then their parents grow around them
    QStringList names = rects.keys();
    std::sort(names.begin(), names.end(), [](const QString &a, const QString &b) { return a.count('/') > b.count('/'); });
    for (const QString &c : names) {
        QRectF r = rects[c].adjusted(-20, -40, 20, 18);
        for (const QString &inner : names)
            if (inner.startsWith(c + "/") && inner.count('/') == c.count('/') + 1 && out.clusters.contains(inner))
                r = r.united(out.clusters[inner].adjusted(-16, -40, 16, 16));
        out.clusters.insert(c, r);
        out.bounds = out.bounds.united(r);
    }
    return out;
}

void sides(const QRectF &a, const QRectF &b, Direction dir, QPointF *fromAt, QPointF *toAt)
{
    const QPointF d = b.center() - a.center();
    const bool hz = horizontal(dir);
    // Mostly along the drawing's direction: leave from the facing sides
    const bool alongAxis = hz ? std::abs(d.x()) >= std::abs(d.y()) * 0.6 : std::abs(d.y()) >= std::abs(d.x()) * 0.6;
    if (alongAxis) {
        if (hz) {
            const bool right = d.x() >= 0;
            *fromAt = QPointF(right ? 1 : 0, 0.5);
            *toAt = QPointF(right ? 0 : 1, 0.5);
        } else {
            const bool down = d.y() >= 0;
            *fromAt = QPointF(0.5, down ? 1 : 0);
            *toAt = QPointF(0.5, down ? 0 : 1);
        }
        return;
    }
    if (hz) {
        const bool down = d.y() >= 0;
        *fromAt = QPointF(0.5, down ? 1 : 0);
        *toAt = QPointF(0.5, down ? 0 : 1);
    } else {
        const bool right = d.x() >= 0;
        *fromAt = QPointF(right ? 1 : 0, 0.5);
        *toAt = QPointF(right ? 0 : 1, 0.5);
    }
}
}
