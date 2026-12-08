#include "wxwarn.h"

#include <QDateTime>
#include <QFile>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>
#include <QXmlStreamReader>

#include <algorithm>

namespace wx
{
namespace
{
qint64 isoSecs(const QString &s)
{
    const QDateTime d = QDateTime::fromString(s.trimmed(), Qt::ISODate);
    return d.isValid() ? d.toSecsSinceEpoch() : 0;
}

QJsonObject readJson(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size() > (32 << 20)) return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

QString levelFrom(const QString &title, const QString &severity)
{
    const QString first = title.section(u' ', 0, 0).toLower();
    if (first == QLatin1String("yellow") || first == QLatin1String("orange") || first == QLatin1String("red")) return first;
    if (severity == QLatin1String("Extreme")) return QStringLiteral("red");
    if (severity == QLatin1String("Severe")) return QStringLiteral("orange");
    if (severity == QLatin1String("Moderate")) return QStringLiteral("yellow");
    return QString();   // Minor ("green") and unknown: not shown as a warning
}

// "lat,lon lat,lon …" (CAP)
QList<double> capPolygon(const QString &text)
{
    QList<double> out;
    for (const QString &pair : text.split(u' ', Qt::SkipEmptyParts)) {
        bool a = false, b = false;
        const double lat = pair.section(u',', 0, 0).toDouble(&a), lon = pair.section(u',', 1, 1).toDouble(&b);
        if (a && b) { out << lat << lon; }
        if (out.size() > 20000) break;
    }
    return out.size() >= 6 ? out : QList<double>();
}

// Names as they're written in warnings: lower case, no accents, Nordic letters spelled out
QString matchFold(QString s)
{
    s = s.toLower();
    s.replace(u'ø', QStringLiteral("oe")).replace(u'æ', QStringLiteral("ae")).replace(u'å', QStringLiteral("aa"));
    QString n = s.normalized(QString::NormalizationForm_KD), out;
    for (const QChar c : std::as_const(n)) if (c.category() != QChar::Mark_NonSpacing) out.append(c);
    return out.simplified();
}

bool hasWords(const QString &hay, const QString &needle)
{
    if (needle.size() < 3) return false;
    const QRegularExpression re(QStringLiteral("(^|[^\\p{L}])") + QRegularExpression::escape(needle) + QStringLiteral("($|[^\\p{L}])"));
    return re.match(hay).hasMatch();
}

QString regionCore(QString a1)
{
    static const QRegularExpression generic(QStringLiteral("\\b(county|fylke|province|provincia|region|regione|state|oblast|voivodeship|kommune|municipality|department|departement|canton|land|district)\\b"));
    a1 = matchFold(a1);
    a1.remove(generic);
    return a1.simplified();
}
}

// ---- A warning ------------------------------------------------------------------

QJsonObject Warning::toJson() const
{
    QJsonArray sh;
    for (const auto &s : shapes) { QJsonArray a; for (double v : s) a.append(std::round(v * 1e4) / 1e4); sh.append(a); }
    return QJsonObject{{"id", id}, {"source", source}, {"level", level}, {"event", event}, {"headline", headline}, {"area", area},
                       {"description", description}, {"instruction", instruction}, {"issuer", issuer}, {"link", link}, {"cap", cap},
                       {"sent", double(sent)}, {"onset", double(onset)}, {"expires", double(expires)},
                       {"zones", QJsonArray::fromStringList(zones)}, {"shapes", sh}};
}

Warning Warning::fromJson(const QJsonObject &o)
{
    Warning w;
    w.id = o.value("id").toString(); w.source = o.value("source").toString(); w.level = o.value("level").toString();
    w.event = o.value("event").toString(); w.headline = o.value("headline").toString(); w.area = o.value("area").toString();
    w.description = o.value("description").toString(); w.instruction = o.value("instruction").toString();
    w.issuer = o.value("issuer").toString(); w.link = o.value("link").toString(); w.cap = o.value("cap").toString();
    w.sent = qint64(o.value("sent").toDouble()); w.onset = qint64(o.value("onset").toDouble()); w.expires = qint64(o.value("expires").toDouble());
    for (const QJsonValue &z : o.value("zones").toArray()) w.zones << z.toString();
    for (const QJsonValue &s : o.value("shapes").toArray()) {
        QList<double> pts;
        for (const QJsonValue &v : s.toArray()) pts << v.toDouble();
        if (pts.size() >= 6) w.shapes << pts;
    }
    return w;
}

QVariantMap Warning::toMap() const
{
    QVariantMap m = toJson().toVariantMap();
    m.remove("shapes");
    m.remove("zones");
    m.insert("sent", double(sent) * 1000);
    m.insert("onset", double(onset) * 1000);
    m.insert("expires", double(expires) * 1000);
    return m;
}

int Warning::rank() const { return level == QLatin1String("red") ? 3 : level == QLatin1String("orange") ? 2 : 1; }

// ---- Where to ask -------------------------------------------------------------------

QString meteoAlarmCountry(const QString &cc)
{
    static const QHash<QString, QString> feeds{
        {"AT", "austria"}, {"BA", "bosnia-herzegovina"}, {"BE", "belgium"}, {"BG", "bulgaria"}, {"CH", "switzerland"}, {"CY", "cyprus"},
        {"CZ", "czechia"}, {"DE", "germany"}, {"DK", "denmark"}, {"EE", "estonia"}, {"ES", "spain"}, {"FI", "finland"}, {"FR", "france"},
        {"GB", "united-kingdom"}, {"GR", "greece"}, {"HR", "croatia"}, {"HU", "hungary"}, {"IE", "ireland"}, {"IL", "israel"},
        {"IS", "iceland"}, {"IT", "italy"}, {"LT", "lithuania"}, {"LU", "luxembourg"}, {"LV", "latvia"}, {"MD", "moldova"},
        {"ME", "montenegro"}, {"MK", "republic-of-north-macedonia"}, {"MT", "malta"}, {"NL", "netherlands"}, {"NO", "norway"},
        {"PL", "poland"}, {"PT", "portugal"}, {"RO", "romania"}, {"RS", "serbia"}, {"SE", "sweden"}, {"SI", "slovenia"},
        {"SK", "slovakia"}, {"UA", "ukraine"}};
    return feeds.value(cc.toUpper());
}

QString usState(const QString &admin1)
{
    static const QHash<QString, QString> states{
        {"alabama", "AL"}, {"alaska", "AK"}, {"arizona", "AZ"}, {"arkansas", "AR"}, {"california", "CA"}, {"colorado", "CO"},
        {"connecticut", "CT"}, {"delaware", "DE"}, {"district of columbia", "DC"}, {"washington, d.c.", "DC"}, {"florida", "FL"},
        {"georgia", "GA"}, {"hawaii", "HI"}, {"idaho", "ID"}, {"illinois", "IL"}, {"indiana", "IN"}, {"iowa", "IA"}, {"kansas", "KS"},
        {"kentucky", "KY"}, {"louisiana", "LA"}, {"maine", "ME"}, {"maryland", "MD"}, {"massachusetts", "MA"}, {"michigan", "MI"},
        {"minnesota", "MN"}, {"mississippi", "MS"}, {"missouri", "MO"}, {"montana", "MT"}, {"nebraska", "NE"}, {"nevada", "NV"},
        {"new hampshire", "NH"}, {"new jersey", "NJ"}, {"new mexico", "NM"}, {"new york", "NY"}, {"north carolina", "NC"},
        {"north dakota", "ND"}, {"ohio", "OH"}, {"oklahoma", "OK"}, {"oregon", "OR"}, {"pennsylvania", "PA"}, {"rhode island", "RI"},
        {"south carolina", "SC"}, {"south dakota", "SD"}, {"tennessee", "TN"}, {"texas", "TX"}, {"utah", "UT"}, {"vermont", "VT"},
        {"virginia", "VA"}, {"washington", "WA"}, {"west virginia", "WV"}, {"wisconsin", "WI"}, {"wyoming", "WY"}, {"puerto rico", "PR"}};
    return states.value(admin1.trimmed().toLower());
}

QString warningsPath(const QString &source, const QString &region)
{
    return cacheDir() + QStringLiteral("/warnings-%1-%2.json").arg(source, region);
}

QString zonesPath() { return cacheDir() + QStringLiteral("/nws-zones.json"); }

// ---- Reading the sources ---------------------------------------------------------------

QList<Warning> parseMeteoAlarm(const QByteArray &atom)
{
    QList<Warning> out;
    QXmlStreamReader x(atom);
    Warning w;
    QString severity, messageType, title;
    bool inEntry = false;
    int depth = 0;
    while (!x.atEnd() && out.size() < 2000) {
        const auto tok = x.readNext();
        if (tok == QXmlStreamReader::StartElement) {
            ++depth;
            const QStringView name = x.name();
            if (name == QLatin1String("entry")) { inEntry = true; w = Warning(); severity.clear(); messageType.clear(); title.clear(); continue; }
            if (!inEntry) continue;
            if (name == QLatin1String("link")) {
                const auto a = x.attributes();
                const QString href = a.value("href").toString();
                if (a.value("type") == QLatin1String("application/cap+xml")) w.cap = href;
                else if (a.value("rel").isEmpty() && href.startsWith(QLatin1String("https://meteoalarm.org"))) w.link = href;
                else if (w.link.isEmpty() && a.value("rel") == QLatin1String("related")) w.link = href;
                continue;
            }
            const QString text = x.readElementText(QXmlStreamReader::SkipChildElements);
            --depth;
            if (name == QLatin1String("polygon")) { const auto p = capPolygon(text); if (!p.isEmpty() && w.shapes.size() < 40) w.shapes << p; }
            else if (name == QLatin1String("areaDesc")) w.area = text.left(400);
            else if (name == QLatin1String("event")) w.event = text.left(120);
            else if (name == QLatin1String("sent")) w.sent = isoSecs(text);
            else if (name == QLatin1String("expires")) w.expires = isoSecs(text);
            else if (name == QLatin1String("onset")) w.onset = isoSecs(text);
            else if (name == QLatin1String("severity")) severity = text;
            else if (name == QLatin1String("message_type")) messageType = text;
            else if (name == QLatin1String("identifier")) w.id = text.left(200);
            else if (name == QLatin1String("title")) title = text.left(300);
        } else if (tok == QXmlStreamReader::EndElement) {
            --depth;
            if (x.name() == QLatin1String("entry") && inEntry) {
                inEntry = false;
                w.source = QStringLiteral("meteoalarm");
                w.level = levelFrom(title, severity);
                w.headline = title;
                w.issuer = QStringLiteral("EUMETNET – MeteoAlarm");
                if (w.onset == 0) w.onset = w.sent;
                if (!w.level.isEmpty() && messageType != QLatin1String("Cancel") && !w.id.isEmpty()) out.append(w);
            }
        }
    }
    return out;
}

void fillFromCap(Warning &w, const QByteArray &capXml)
{
    QXmlStreamReader x(capXml);
    struct Info { QString lang, event, headline, description, instruction, sender, web; };
    QList<Info> infos;
    Info cur;
    bool inInfo = false, inArea = false;
    while (!x.atEnd()) {
        const auto tok = x.readNext();
        if (tok == QXmlStreamReader::StartElement) {
            const QStringView n = x.name();
            if (n == QLatin1String("info")) { inInfo = true; cur = Info(); continue; }
            if (!inInfo) continue;
            if (n == QLatin1String("area")) { inArea = true; continue; }
            if (inArea || n == QLatin1String("parameter") || n == QLatin1String("eventCode")) continue;
            if (n == QLatin1String("language")) cur.lang = x.readElementText();
            else if (n == QLatin1String("event")) cur.event = x.readElementText().left(120);
            else if (n == QLatin1String("headline")) cur.headline = x.readElementText().left(300);
            else if (n == QLatin1String("description")) cur.description = x.readElementText().left(4000);
            else if (n == QLatin1String("instruction")) cur.instruction = x.readElementText().left(4000);
            else if (n == QLatin1String("senderName")) cur.sender = x.readElementText().left(160);
            else if (n == QLatin1String("web")) cur.web = x.readElementText().left(400);
        } else if (tok == QXmlStreamReader::EndElement) {
            if (x.name() == QLatin1String("area")) inArea = false;
            else if (x.name() == QLatin1String("info") && inInfo) { inInfo = false; infos.append(cur); }
        }
    }
    if (infos.isEmpty()) return;
    const Info *pick = &infos.first();
    for (const Info &i : infos) if (i.lang.startsWith(QLatin1String("en"), Qt::CaseInsensitive)) { pick = &i; break; }
    if (!pick->event.isEmpty()) w.event = pick->event;
    if (!pick->headline.isEmpty()) w.headline = pick->headline;
    w.description = pick->description;
    w.instruction = pick->instruction;
    if (!pick->sender.isEmpty()) w.issuer = pick->sender;   // the source (MeteoAlarm) is said beside it
}

QList<QList<double>> shapesOf(const QJsonObject &g)
{
    QList<QList<double>> out;
    auto ring = [&](const QJsonArray &r) {
        QList<double> pts;
        for (const QJsonValue &p : r) { const QJsonArray a = p.toArray(); if (a.size() >= 2) pts << a[1].toDouble() << a[0].toDouble(); }
        if (pts.size() >= 6 && out.size() < 60) out << pts;
    };
    const QString type = g.value("type").toString();
    if (type == QLatin1String("Polygon")) { const QJsonArray rings = g.value("coordinates").toArray(); if (!rings.isEmpty()) ring(rings[0].toArray()); }
    else if (type == QLatin1String("MultiPolygon")) for (const QJsonValue &poly : g.value("coordinates").toArray()) { const QJsonArray rings = poly.toArray(); if (!rings.isEmpty()) ring(rings[0].toArray()); }
    return out;
}

QList<Warning> parseNws(const QByteArray &geojson)
{
    QList<Warning> out;
    const QJsonObject doc = QJsonDocument::fromJson(geojson).object();
    for (const QJsonValue &f : doc.value("features").toArray()) {
        const QJsonObject p = f.toObject().value("properties").toObject();
        if (p.value("messageType").toString() == QLatin1String("Cancel") || p.value("status").toString() != QLatin1String("Actual")) continue;
        Warning w;
        w.source = QStringLiteral("nws");
        w.id = p.value("id").toString().left(200);
        w.event = p.value("event").toString().left(120);
        w.headline = p.value("headline").toString().left(300);
        w.area = p.value("areaDesc").toString().left(1000);
        w.description = p.value("description").toString().left(4000);
        w.instruction = p.value("instruction").toString().left(4000);
        w.issuer = p.value("senderName").toString().left(160);
        if (w.issuer.isEmpty()) w.issuer = QStringLiteral("National Weather Service");
        w.sent = isoSecs(p.value("sent").toString());
        w.onset = isoSecs(p.value("onset").toString());
        if (!w.onset) w.onset = isoSecs(p.value("effective").toString());
        w.expires = isoSecs(p.value("ends").toString());
        if (!w.expires) w.expires = isoSecs(p.value("expires").toString());
        const QString sev = p.value("severity").toString();
        w.level = sev == QLatin1String("Extreme") ? QStringLiteral("red") : sev == QLatin1String("Severe") ? QStringLiteral("orange") : QStringLiteral("yellow");
        w.link = QStringLiteral("https://alerts.weather.gov");
        for (const QJsonValue &z : p.value("affectedZones").toArray()) {
            const QString u = z.toString();
            if (u.startsWith(QLatin1String("https://api.weather.gov/zones/")) && w.zones.size() < 200) w.zones << u;
        }
        w.shapes = shapesOf(f.toObject().value("geometry").toObject());
        if (!w.id.isEmpty()) out.append(w);
        if (out.size() >= 1000) break;
    }
    return out;
}

// ---- Matching ---------------------------------------------------------------------------

bool inside(double lat, double lon, const QList<double> &s)
{
    bool in = false;
    const int n = int(s.size() / 2);
    for (int i = 0, j = n - 1; i < n; j = i++) {
        const double yi = s[2 * i], xi = s[2 * i + 1], yj = s[2 * j], xj = s[2 * j + 1];
        if (((yi > lat) != (yj > lat)) && (lon < (xj - xi) * (lat - yi) / (yj - yi) + xi)) in = !in;
    }
    return in;
}

bool covers(const Warning &w, const Place &p, const QHash<QString, QList<QList<double>>> &zoneShapes)
{
    for (const auto &s : w.shapes) if (inside(p.lat, p.lon, s)) return true;
    if (!w.shapes.isEmpty()) return false;   // an outline that misses the place is the answer
    bool anyZone = false;
    for (const QString &z : w.zones) {
        const auto it = zoneShapes.constFind(z);
        if (it == zoneShapes.constEnd()) continue;
        anyZone = true;
        for (const auto &s : *it) if (inside(p.lat, p.lon, s)) return true;
    }
    if (anyZone && w.zones.size() == zoneShapes.size()) return false;
    // By name: the place itself, or (in Europe) its region
    const QString area = matchFold(w.area);
    const QString name = matchFold(p.name);
    if (w.source == QLatin1String("nws")) {
        for (QString item : area.split(u';')) {
            item = item.section(u'(', 0, 0).trimmed();
            if (item.size() >= 3 && (name == item || name.startsWith(item + u' '))) return true;
        }
        return false;
    }
    if (hasWords(area, name)) return true;
    const QString region = regionCore(p.admin1);
    return hasWords(area, region);
}

QList<Warning> warningsFor(const Place &p, qint64 now)
{
    QList<Warning> list;
    QHash<QString, QList<QList<double>>> zones;
    const QString country = meteoAlarmCountry(p.cc);
    if (!country.isEmpty())
        for (const QJsonValue &v : readJson(warningsPath(QStringLiteral("meteoalarm"), country)).value("list").toArray()) list << Warning::fromJson(v.toObject());
    if (p.cc == QLatin1String("US")) {
        const QString st = usState(p.admin1);
        if (!st.isEmpty()) {
            for (const QJsonValue &v : readJson(warningsPath(QStringLiteral("nws"), st)).value("list").toArray()) list << Warning::fromJson(v.toObject());
            const QJsonObject z = readJson(zonesPath());
            for (auto it = z.constBegin(); it != z.constEnd(); ++it) {
                QList<QList<double>> shapes;
                for (const QJsonValue &s : it.value().toObject().value("shapes").toArray()) {
                    QList<double> pts;
                    for (const QJsonValue &v : s.toArray()) pts << v.toDouble();
                    if (pts.size() >= 6) shapes << pts;
                }
                zones.insert(it.key(), shapes);
            }
        }
    }
    QList<Warning> out;
    QSet<QString> seen;
    for (const Warning &w : std::as_const(list)) {
        if (w.expires && w.expires <= now) continue;
        if (seen.contains(w.id)) continue;
        QHash<QString, QList<QList<double>>> mine;
        for (const QString &z : w.zones) if (zones.contains(z)) mine.insert(z, zones.value(z));
        if (!covers(w, p, mine)) continue;
        seen.insert(w.id);
        out << w;
    }
    std::sort(out.begin(), out.end(), [](const Warning &a, const Warning &b) { return a.rank() != b.rank() ? a.rank() > b.rank() : a.onset < b.onset; });
    return out;
}
}
