#pragma once
// Official weather warnings: EUMETNET – MeteoAlarm's feed for each country in
// Europe (Atom with CAP; the issuer's own words from each warning's CAP
// document), and the US National Weather Service's alerts for a state. Both
// are asked for the country or the state only, never the place; the match to
// your places happens here, by the warning's area (its outline, or its zones'
// outlines for the NWS, or its area's name).
//
// warnings-<source>-<region>.json in the cache: {v: 1, fetched, checked,
//   expires, lastModified, list: [warning]}; a warning: {id, source
//   ("meteoalarm"|"nws"), level ("yellow"|"orange"|"red"), event, headline,
//   area, description, instruction, issuer, sent, onset, expires (seconds),
//   link, cap (its CAP document), zones: [NWS zone URLs], shapes: [[lat, lon, …]]}
// nws-zones.json: {zone URL: {fetched, shapes}} (kept 30 days)
#include "wxcore.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QVariantList>

namespace wx
{
struct Warning
{
    QString id, source, level, event, headline, area, description, instruction, issuer, link, cap;
    qint64 sent = 0, onset = 0, expires = 0;
    QStringList zones;
    QList<QList<double>> shapes;   // each: lat, lon, lat, lon, …

    QJsonObject toJson() const;
    static Warning fromJson(const QJsonObject &o);
    QVariantMap toMap() const;
    int rank() const;   // yellow 1, orange 2, red 3
};

/** "norway" for NO: the MeteoAlarm feed's country; "" outside MeteoAlarm. */
QString meteoAlarmCountry(const QString &cc);
/** "NY" for a place in New York state; "" when not a US state's name. */
QString usState(const QString &admin1);

QList<Warning> parseMeteoAlarm(const QByteArray &atom);
/** The issuer's own words from the warning's CAP document: English when given. */
void fillFromCap(Warning &w, const QByteArray &capXml);
QList<Warning> parseNws(const QByteArray &geojson);
/** Outlines from a GeoJSON geometry (Polygon or MultiPolygon). */
QList<QList<double>> shapesOf(const QJsonObject &geometry);

/** Where the cache keeps a region's warnings ("meteoalarm", "norway"). */
QString warningsPath(const QString &source, const QString &region);
QString zonesPath();

/** The warnings for a place now in force or to come (not ended), worst first. */
QList<Warning> warningsFor(const Place &p, qint64 now);
/** Does this warning cover the place? (outline, zones' outlines, then names) */
bool covers(const Warning &w, const Place &p, const QHash<QString, QList<QList<double>>> &zoneShapes);
bool inside(double lat, double lon, const QList<double> &shape);
}
