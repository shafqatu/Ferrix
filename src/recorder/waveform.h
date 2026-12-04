#pragma once
// A waveform drawn as bars, for the stage and the list: a recording's peaks
// (or, with live set, the recording in progress, scrolling with the
// playhead three quarters across), with the playhead, a selection and its
// handles, markers as dashed lines with numbered flags, and the quiet
// stretch noise reduction learned from. Every colour is set from QML.
#include <QByteArray>
#include <QColor>
#include <QQuickPaintedItem>
#include <QVariantList>

namespace Rec
{
class Waveform : public QQuickPaintedItem
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Waveform)
    Q_PROPERTY(QByteArray peaks READ peaks WRITE setPeaks NOTIFY changed)
    Q_PROPERTY(bool live READ live WRITE setLive NOTIFY changed)                 // the Recorder's peaks
    Q_PROPERTY(double span READ span WRITE setSpan NOTIFY changed)               // live: seconds across
    Q_PROPERTY(double duration READ duration WRITE setDuration NOTIFY changed)   // 0: from the peaks
    Q_PROPERTY(double viewFrom READ viewFrom WRITE setViewFrom NOTIFY changed)   // the part shown (seconds)
    Q_PROPERTY(double viewTo READ viewTo WRITE setViewTo NOTIFY changed)         // 0: the end
    Q_PROPERTY(double position READ position WRITE setPosition NOTIFY changed)   // the playhead; −1 none
    Q_PROPERTY(double selectionFrom READ selectionFrom WRITE setSelectionFrom NOTIFY changed)   // −1 none
    Q_PROPERTY(double selectionTo READ selectionTo WRITE setSelectionTo NOTIFY changed)
    Q_PROPERTY(double noiseFrom READ noiseFrom WRITE setNoiseFrom NOTIFY changed)               // −1 none
    Q_PROPERTY(double noiseTo READ noiseTo WRITE setNoiseTo NOTIFY changed)
    Q_PROPERTY(QString noiseLabel READ noiseLabel WRITE setNoiseLabel NOTIFY changed)
    Q_PROPERTY(QVariantList markers READ markers WRITE setMarkers NOTIFY changed)              // [{name, time}]
    Q_PROPERTY(bool flags READ flags WRITE setFlags NOTIFY changed)                            // numbered flags on markers
    Q_PROPERTY(bool flagsAtBottom READ flagsAtBottom WRITE setFlagsAtBottom NOTIFY changed)
    Q_PROPERTY(bool dim READ dim WRITE setDim NOTIFY changed)                                  // paused: all in dimColor
    Q_PROPERTY(bool centerLine READ centerLine WRITE setCenterLine NOTIFY changed)
    Q_PROPERTY(int barWidth READ barWidth WRITE setBarWidth NOTIFY changed)
    Q_PROPERTY(int barGap READ barGap WRITE setBarGap NOTIFY changed)
    Q_PROPERTY(double gain READ gain WRITE setGain NOTIFY changed)                             // taller bars (thumbnails)
    Q_PROPERTY(QColor color MEMBER m_color NOTIFY changed)
    Q_PROPERTY(QColor dimColor MEMBER m_dimColor NOTIFY changed)
    Q_PROPERTY(QColor selectionColor MEMBER m_selectionColor NOTIFY changed)
    Q_PROPERTY(QColor handleColor MEMBER m_handleColor NOTIFY changed)
    Q_PROPERTY(QColor markerColor MEMBER m_markerColor NOTIFY changed)
    Q_PROPERTY(QColor markerTextColor MEMBER m_markerTextColor NOTIFY changed)
    Q_PROPERTY(QColor playheadColor MEMBER m_playheadColor NOTIFY changed)
    Q_PROPERTY(QColor lineColor MEMBER m_lineColor NOTIFY changed)
    Q_PROPERTY(QColor noiseColor MEMBER m_noiseColor NOTIFY changed)

  public:
    explicit Waveform(QQuickItem *parent = nullptr);
    void paint(QPainter *painter) override;

    QByteArray peaks() const { return m_peaks; }
    void setPeaks(const QByteArray &p);
    bool live() const { return m_live; }
    void setLive(bool on);
    double span() const { return m_span; }
    void setSpan(double s) { set(m_span, std::max(1.0, s)); }
    double duration() const { return m_duration; }
    void setDuration(double d) { set(m_duration, d); }
    double viewFrom() const { return m_viewFrom; }
    void setViewFrom(double v) { set(m_viewFrom, v); }
    double viewTo() const { return m_viewTo; }
    void setViewTo(double v) { set(m_viewTo, v); }
    double position() const { return m_position; }
    void setPosition(double p) { set(m_position, p); }
    double selectionFrom() const { return m_selFrom; }
    void setSelectionFrom(double v) { set(m_selFrom, v); }
    double selectionTo() const { return m_selTo; }
    void setSelectionTo(double v) { set(m_selTo, v); }
    double noiseFrom() const { return m_noiseFrom; }
    void setNoiseFrom(double v) { set(m_noiseFrom, v); }
    double noiseTo() const { return m_noiseTo; }
    void setNoiseTo(double v) { set(m_noiseTo, v); }
    QString noiseLabel() const { return m_noiseLabel; }
    void setNoiseLabel(const QString &s);
    QVariantList markers() const { return m_markers; }
    void setMarkers(const QVariantList &m);
    bool flags() const { return m_flags; }
    void setFlags(bool on) { set(m_flags, on); }
    bool flagsAtBottom() const { return m_flagsAtBottom; }
    void setFlagsAtBottom(bool on) { set(m_flagsAtBottom, on); }
    bool dim() const { return m_dim; }
    void setDim(bool on) { set(m_dim, on); }
    bool centerLine() const { return m_centerLine; }
    void setCenterLine(bool on) { set(m_centerLine, on); }
    int barWidth() const { return m_barWidth; }
    void setBarWidth(int w) { set(m_barWidth, std::max(1, w)); }
    int barGap() const { return m_barGap; }
    void setBarGap(int g) { set(m_barGap, std::max(0, g)); }
    double gain() const { return m_gain; }
    void setGain(double g) { set(m_gain, g); }

    // The time under an x, and the x of a time (for dragging handles and seeking)
    Q_INVOKABLE double timeAt(double x) const;
    Q_INVOKABLE double xAt(double seconds) const;
    // The seconds the peaks cover
    Q_INVOKABLE double peaksDuration() const;

  signals:
    void changed();

  private:
    template <typename T> void set(T &field, const T &value)
    {
        if (field == value) return;
        field = value;
        emit changed();
        update();
    }
    void window(double *from, double *to) const;
    const QByteArray &source() const;

    QByteArray m_peaks;
    bool m_live = false;
    double m_span = 30, m_duration = 0, m_viewFrom = 0, m_viewTo = 0, m_position = -1;
    double m_selFrom = -1, m_selTo = -1, m_noiseFrom = -1, m_noiseTo = -1;
    QString m_noiseLabel;
    QVariantList m_markers;
    bool m_flags = true, m_flagsAtBottom = false, m_dim = false, m_centerLine = true;
    int m_barWidth = 2, m_barGap = 2;
    double m_gain = 1;
    QColor m_color = Qt::white, m_dimColor = QColor(120, 120, 120), m_selectionColor = QColor(37, 99, 235, 70);
    QColor m_handleColor = QColor(96, 165, 250), m_markerColor = QColor(245, 158, 11), m_markerTextColor = QColor(20, 20, 20);
    QColor m_playheadColor = QColor(239, 68, 68), m_lineColor = QColor(255, 255, 255, 60), m_noiseColor = QColor(245, 158, 11, 90);
    QMetaObject::Connection m_liveConnection, m_timeConnection;
};
}
