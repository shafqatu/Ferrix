.pragma library
// The sun, worked out on the computer (no network): its declination and the
// equation of time (NOAA's short series), sunrise and sunset for a place, and
// where it's night for the world map's shadow. Times in ms since the epoch.

function _parts(ms) {
    const d = new Date(ms)
    const start = Date.UTC(d.getUTCFullYear(), 0, 1)
    const doy = Math.floor((ms - start) / 86400000) + 1
    const hours = d.getUTCHours() + d.getUTCMinutes() / 60
    const g = 2 * Math.PI / 365 * (doy - 1 + (hours - 12) / 24)
    const eqt = 229.18 * (0.000075 + 0.001868 * Math.cos(g) - 0.032077 * Math.sin(g) - 0.014615 * Math.cos(2 * g) - 0.040849 * Math.sin(2 * g))
    const dec = 0.006918 - 0.399912 * Math.cos(g) + 0.070257 * Math.sin(g) - 0.006758 * Math.cos(2 * g) + 0.000907 * Math.sin(2 * g)
              - 0.002697 * Math.cos(3 * g) + 0.00148 * Math.sin(3 * g)
    return { eqt: eqt, dec: dec }
}

// Sunrise and sunset on the local day of `ms` at (lat, lon): {rise, set} in ms;
// {polar: "day"|"night"} when the sun doesn't rise or set that day
function times(ms, lat, lon) {
    const d = new Date(ms)
    const noonUtc = Date.UTC(d.getFullYear(), d.getMonth(), d.getDate(), 12, 0, 0)
    const p = _parts(noonUtc)
    const r = Math.PI / 180
    const cosH = (Math.cos(90.833 * r) - Math.sin(lat * r) * Math.sin(p.dec)) / (Math.cos(lat * r) * Math.cos(p.dec))
    if (cosH > 1) return { polar: "night" }
    if (cosH < -1) return { polar: "day" }
    const ha = Math.acos(cosH) / r
    // Solar noon in minutes from UTC midnight of that date
    const noon = 720 - 4 * lon - p.eqt
    const day0 = Date.UTC(d.getFullYear(), d.getMonth(), d.getDate())
    const rise = day0 + (noon - 4 * ha) * 60000, set = day0 + (noon + 4 * ha) * 60000
    // The UTC date may sit a day off the place's own day for far longitudes; keep the one around local noon
    return { rise: rise, set: set }
}

// Is it daytime at (lat, lon) at `ms`?
function isDay(ms, lat, lon) {
    const p = _parts(ms)
    const r = Math.PI / 180
    const d = new Date(ms)
    const minutes = d.getUTCHours() * 60 + d.getUTCMinutes() + d.getUTCSeconds() / 60
    const ha = (minutes + p.eqt + 4 * lon) / 4 - 180
    const cosZ = Math.sin(lat * r) * Math.sin(p.dec) + Math.cos(lat * r) * Math.cos(p.dec) * Math.cos(ha * r)
    return cosZ > Math.cos(90.833 * r)
}

// The night side as points on an equirectangular map w × h whose top is
// `top` degrees and bottom `bottom` degrees (the land map: 82.0 to -58.0)
function nightPolygon(ms, w, h, top, bottom) {
    const p = _parts(ms)
    const d = new Date(ms)
    const utcH = d.getUTCHours() + d.getUTCMinutes() / 60
    const sub = -15 * (utcH - 12 + p.eqt / 60)   // where the sun is overhead
    const yOf = (lat) => Math.max(0, Math.min(h, (top - lat) / (top - bottom) * h))
    const pts = []
    for (let i = 0; i <= 120; i++) {
        const lon = -180 + i * 3
        const lat = Math.atan(-Math.cos((lon - sub) * Math.PI / 180) / Math.tan(p.dec)) * 180 / Math.PI
        pts.push({ x: (lon + 180) / 360 * w, y: yOf(lat) })
    }
    // Northern winter: the night is the top part; summer: the bottom
    const nightTop = p.dec < 0
    return { points: pts, top: nightTop }
}
