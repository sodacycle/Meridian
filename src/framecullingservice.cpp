#include "framecullingservice.h"
#include "workers.h"
#include "fitspixelreader.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QVariantMap>
#include <QMap>
#include <QHash>
#include <QPair>
#include <QDateTime>
#include <QMutex>
#include <numeric>
#include <QtConcurrentRun>
#include <QtConcurrentMap>
#include <algorithm>
#include <cmath>

class FrameCullingService::Measured
{
public:
    FrameQuality of(const QString &path)
    {
        const QFileInfo info(path);
        const qint64 size = info.size(), changed = info.lastModified().toMSecsSinceEpoch();
        {
            QMutexLocker lock(&m_lock);
            const auto it = m_known.constFind(path);
            if (it != m_known.constEnd() && it->size == size && it->changed == changed) return it->quality;
        }
        const FrameQuality quality = StarFinder::analyze(FitsPixelReader::read(path));
        if (quality.readable) {
            QMutexLocker lock(&m_lock);
            m_known.insert(path, { size, changed, quality });
        }
        return quality;
    }

private:
    struct Entry { qint64 size = 0, changed = 0; FrameQuality quality; };
    QMutex m_lock;
    QHash<QString, Entry> m_known;
};

FrameCullingService::FrameCullingService(QObject *parent)
    : QObject(parent), m_measured(std::make_shared<Measured>())
{
    m_watcher = new QFutureWatcher<FrameQuality>(this);
    connect(m_watcher, &QFutureWatcher<FrameQuality>::finished,
            this, &FrameCullingService::onControlFinished);

    m_recWatcher = new QFutureWatcher<FrameQuality>(this);
    connect(m_recWatcher, &QFutureWatcher<FrameQuality>::finished,
            this, &FrameCullingService::onRecommendFinished);
    connect(m_recWatcher, &QFutureWatcher<FrameQuality>::progressValueChanged,
            this, [this](int value) { m_recommendDone = value; emit recommendProgress(); });

    m_batchWatcher = new QFutureWatcher<FrameQuality>(this);
    connect(m_batchWatcher, &QFutureWatcher<FrameQuality>::finished,
            this, &FrameCullingService::onBatchFinished);
    connect(m_batchWatcher, &QFutureWatcher<FrameQuality>::progressValueChanged,
            this, [this](int value) { m_batchDone = value; emit batchProgress(); });
}

FrameCullingService::~FrameCullingService()
{
    for (QFutureWatcherBase *watcher : findChildren<QFutureWatcherBase *>()) {
        watcher->cancel();
        watcher->waitForFinished();
    }
}

static double controlScore(const FrameQuality &q)
{
    if (!q.valid || q.usableStarCount <= 0 || q.medianFwhm <= 0.0)
        return -1.0;
    const double snr = q.backgroundNoise > 0.0 ? q.medianStarFlux / q.backgroundNoise
                                               : q.medianStarFlux;
    return static_cast<double>(q.usableStarCount) * std::log(1.0 + std::max(0.0, snr))
           / (q.medianFwhm * (1.0 + q.medianEccentricity));
}

static double apart(double raA, double decA, double raB, double decB)
{
    double across = std::fabs(raA - raB);
    if (across > 180.0) across = 360.0 - across;
    return std::hypot(across * std::cos((decA + decB) / 2.0 * 3.14159265358979323846 / 180.0), decA - decB);
}

static double middleOf(QList<double> values)
{
    if (values.isEmpty()) return 0.0;
    std::sort(values.begin(), values.end());
    const qsizetype n = values.size();
    return n % 2 ? values.at(n / 2) : 0.5 * (values.at(n / 2 - 1) + values.at(n / 2));
}

QList<FrameCullingService::Place> FrameCullingService::placesOf(const QStringList &paths, const QVariantMap &places)
{
    QList<Place> found;
    if (places.isEmpty()) return found;
    found.reserve(paths.size());
    for (const QString &path : paths) {
        const QVariantMap at = places.value(path).toMap();
        Place place;
        bool raOk = false, decOk = false;
        place.ra = at.value("ra").toDouble(&raOk);
        place.dec = at.value("dec").toDouble(&decOk);
        place.known = raOk && decOk;
        found.append(place);
    }
    return found;
}

QList<FrameCullingService::Neighbours> FrameCullingService::compareNearby(const QList<FrameQuality> &photos,
                                                                         const QList<Place> &places)
{
    constexpr double kNear = 0.2, kReach = 0.6;
    constexpr int kWanted = 8, kLeast = 3;

    QList<Neighbours> all(photos.size());
    if (places.size() != photos.size()) return all;
    QHash<QPair<int, int>, Neighbours> known;
    for (qsizetype i = 0; i < photos.size(); ++i) {
        const Place &here = places.at(i);
        if (!here.known) continue;
        const QPair<int, int> spot(qRound(here.ra * 20.0), qRound(here.dec * 20.0));
        const auto it = known.constFind(spot);
        if (it != known.constEnd()) { all[i] = *it; continue; }

        QList<QPair<double, qsizetype>> around;
        int near = 0;
        for (qsizetype j = 0; j < photos.size(); ++j) {
            const Place &there = places.at(j);
            const FrameQuality &q = photos.at(j);
            if (!there.known || !q.valid || q.usableStarCount < kLeastStars || q.brightStarFlux <= 0.0) continue;
            const double distance = apart(here.ra, here.dec, there.ra, there.dec);
            if (distance > kReach) continue;
            around.append({ distance, j });
            if (distance <= kNear) ++near;
        }
        std::sort(around.begin(), around.end());
        around.resize(std::min<qsizetype>(around.size(), std::max(near, kWanted)));

        Neighbours mine;
        if (around.size() >= kLeast) {
            QList<double> stars, flux, noise;
            for (const auto &one : std::as_const(around)) {
                const FrameQuality &q = photos.at(one.second);
                stars << q.usableStarCount;
                flux << q.brightStarFlux;
                noise << q.backgroundNoise / q.brightStarFlux;
            }
            mine = { true, middleOf(stars), middleOf(flux), middleOf(noise) };
        }
        known.insert(spot, mine);
        all[i] = mine;
    }
    return all;
}

struct CullingThresholds {
    double starPass, starReject;
    double fluxLow, fluxReject;
    double fwhmPass, fwhmReject;
    double eccPass, eccReject;
    double noisePass, noiseReject;
};

static CullingThresholds thresholdsFor(const QString &sensitivity)
{
    if (sensitivity == "conservative")
        return { 0.75, 0.55,  0.70, 0.55,  0.40, 0.60,  0.40, 0.65,  0.50, 0.80 };
    if (sensitivity == "aggressive")
        return { 0.92, 0.80,  0.88, 0.80,  0.15, 0.22,  0.15, 0.25,  0.18, 0.30 };
    return { 0.85, 0.70,  0.80, 0.70,  0.25, 0.35,  0.25, 0.40,  0.30, 0.50 };
}

static CullingThresholds customThresholdsFrom(const QVariantMap &m)
{
    auto frac = [&](const char *key, double fallback) {
        return m.contains(key) ? m.value(key).toDouble() / 100.0 : fallback;
    };
    CullingThresholds t;
    t.starPass    = 1.0 - frac("starOk", 0.15);
    t.starReject  = 1.0 - frac("starReject", 0.30);
    t.fluxLow     = 1.0 - frac("brightOk", 0.20);
    t.fluxReject  = 1.0 - frac("brightReject", 0.30);
    t.fwhmPass    = frac("fwhmOk", 0.25);
    t.fwhmReject  = frac("fwhmReject", 0.35);
    t.eccPass     = frac("eccOk", 0.25);
    t.eccReject   = frac("eccReject", 0.40);
    t.noisePass   = frac("noiseOk", 0.30);
    t.noiseReject = frac("noiseReject", 0.50);
    return t;
}

static double stretch(double eccentricity)
{
    return std::min(20.0, 1.0 / std::sqrt(std::max(1e-6, 1.0 - eccentricity * eccentricity)));
}

static QString statusHigh(double dev, double passLimit, double rejectLimit)
{
    if (dev > rejectLimit) return "bad";
    if (dev > passLimit)   return "ok";
    return "good";
}

static QString translated(const QString &english)
{
    return english.isEmpty() ? QString()
                             : FrameCullingService::tr(english.toUtf8().constData());
}

static QVariantMap classifyFrame(const QString &path, const FrameQuality &q,
                                 const FrameQuality &control,
                                 const CullingThresholds &t,
                                 const QStringList &enabled,
                                 double starBaseline,
                                 double fluxBaseline,
                                 double noiseBaseline)
{
    QVariantMap frame;
    frame["path"]         = path;
    frame["file"]         = QFileInfo(path).fileName();
    frame["usableStars"]  = q.usableStarCount;
    frame["decision"]     = "auto";

    constexpr double kRoundStars = 0.35;
    if (!q.valid || q.usableStarCount < 15) {
        frame["classification"] = "INSUFFICIENT";
        frame["unreadable"]     = !q.readable;
        const QString reason = q.readable ? QT_TRANSLATE_NOOP("FrameCullingService", "Too few usable stars")
                                             : QT_TRANSLATE_NOOP("FrameCullingService", "Could not be read");
        frame["primaryReason"]  = translated(reason);
        frame["reasonSource"]   = reason;
        frame["metrics"]        = QVariantList();
        return frame;
    }

    const double fwhmDev  = control.medianFwhm > 0.0
        ? (q.medianFwhm - control.medianFwhm) / control.medianFwhm : 0.0;
    const double eccDev   = stretch(q.medianEccentricity) / stretch(control.medianEccentricity) - 1.0;
    const double starRatio = starBaseline > 0.0
        ? static_cast<double>(q.usableStarCount) / starBaseline : 1.0;
    const double fluxRatio = fluxBaseline > 0.0
        ? q.brightStarFlux / fluxBaseline : 1.0;
    const double noiseDev = noiseBaseline > 0.0
        ? q.backgroundNoise / (noiseBaseline * std::max(1.0, fluxRatio)) - 1.0 : 0.0;

    const QString starStatus = starRatio < t.starReject ? "bad" : (starRatio < t.starPass ? "ok" : "good");
    const QString fluxStatus = fluxRatio < t.fluxReject ? "bad" : (fluxRatio < t.fluxLow ? "ok" : "good");
    const QString fwhmStatus  = statusHigh(fwhmDev, t.fwhmPass, t.fwhmReject);
    const QString eccStatus   = q.medianEccentricity < kRoundStars ? QStringLiteral("good")
                                                                  : statusHigh(eccDev, t.eccPass, t.eccReject);
    const QString noiseStatus = statusHigh(noiseDev, t.noisePass, t.noiseReject);

    struct MetricRow { QString id; QString key; QString reason; QString status; double dev; };
    const QList<MetricRow> rows = {
        { "fwhm",         QT_TRANSLATE_NOOP("FrameCullingService", "FWHM"),         QT_TRANSLATE_NOOP("FrameCullingService", "Excessive FWHM"),        fwhmStatus,  fwhmDev },
        { "starcount",    QT_TRANSLATE_NOOP("FrameCullingService", "Star Count"),   QT_TRANSLATE_NOOP("FrameCullingService", "Low star count"),        starStatus,  starRatio - 1.0 },
        { "brightness",   QT_TRANSLATE_NOOP("FrameCullingService", "Brightness"),   QT_TRANSLATE_NOOP("FrameCullingService", "Low star brightness"),   fluxStatus,  fluxRatio - 1.0 },
        { "eccentricity", QT_TRANSLATE_NOOP("FrameCullingService", "Eccentricity"), QT_TRANSLATE_NOOP("FrameCullingService", "Excessive elongation"),  eccStatus,   eccDev },
        { "noise",        QT_TRANSLATE_NOOP("FrameCullingService", "Noise"),        QT_TRANSLATE_NOOP("FrameCullingService", "High background noise"), noiseStatus, noiseDev }
    };

    QVariantList metrics;
    int worst = 0;
    QString worstReason;
    for (const MetricRow &row : rows) {
        if (!enabled.contains(row.id)) continue;
        const int rank = row.status == "bad" ? 2 : (row.status == "ok" ? 1 : 0);
        if (rank > worst) { worst = rank; worstReason = row.reason; }
        QVariantMap m;
        m["key"]    = translated(row.key);
        m["source"] = row.key;
        m["delta"]  = qRound(row.dev * 100.0);
        m["status"] = row.status;
        metrics.append(m);
    }

    frame["metrics"]        = metrics;
    frame["classification"] = worst == 2 ? "REJECT" : (worst == 1 ? "BORDERLINE" : "PASS");
    frame["primaryReason"]  = translated(worstReason);
    frame["reasonSource"]   = worstReason;
    return frame;
}

QString FrameCullingService::selectControlImage()
{
    return QFileDialog::getOpenFileName(nullptr,
        tr("Select Control Image"),
        QString(),
        tr("FITS Images (%1)").arg("*.fit *.fits *.fts"));
}

void FrameCullingService::analyzeControl(const QString &path)
{
    if (m_analyzing || path.isEmpty())
        return;

    m_analyzing         = true;
    m_controlBefore     = m_controlPath;
    m_recommendedBefore = m_controlRecommended;
    m_controlPath       = path;
    m_controlRecommended = false;
    setStopped(-1, 0);
    emit analyzingChanged();
    emit controlChanged();

    QFuture<FrameQuality> future = QtConcurrent::run(&Workers::jobs(), [path, measured = m_measured]() -> FrameQuality {
        return measured->of(path);
    });
    m_watcher->setFuture(future);
}

void FrameCullingService::recommendControlImage(const QStringList &candidatePaths, const QVariantMap &places)
{
    if (m_analyzing || m_recommending || m_batchAnalyzing || candidatePaths.isEmpty())
        return;

    m_recommendCandidates.clear();
    const qsizetype wanted = std::min<qsizetype>(candidatePaths.size(), recommendLimit());
    for (qsizetype i = 0; i < wanted; ++i)
        m_recommendCandidates << candidatePaths.at(i * candidatePaths.size() / wanted);
    m_recommendPlaces = placesOf(m_recommendCandidates, places);
    setStopped(-1, 0);
    m_recommending   = true;
    m_recommendDone  = 0;
    m_recommendTotal = m_recommendCandidates.size();
    emit recommendingChanged();
    emit recommendProgress();

    QFuture<FrameQuality> future = QtConcurrent::mapped(&Workers::photos(), m_recommendCandidates,
        [measured = m_measured](const QString &path) -> FrameQuality { return measured->of(path); });
    m_recWatcher->setFuture(future);
}

void FrameCullingService::onRecommendFinished()
{
    m_recommending = false;
    emit recommendingChanged();
    if (m_recWatcher->isCanceled()) {
        setStopped(m_recommendDone, m_recommendTotal);
        return;
    }

    const QList<FrameQuality> results = m_recWatcher->future().results();
    const QList<Neighbours> nearby = compareNearby(results, m_recommendPlaces);

    int    bestIndex = -1;
    double bestScore = 0.0;
    for (int i = 0; i < results.size(); ++i) {
        double score = controlScore(results[i]);
        if (!m_recommendPlaces.isEmpty() && score > 0.0) {
            if (!nearby[i].enough) continue;
            const double cleaner = nearby[i].noise * results[i].brightStarFlux / std::max(1e-9, results[i].backgroundNoise);
            score = std::min(1.5, results[i].usableStarCount / std::max(1.0, nearby[i].stars)) * std::min(1.5, cleaner)
                    / (results[i].medianFwhm * (1.0 + results[i].medianEccentricity));
        }
        if (score > bestScore && results[i].usableStarCount >= kLeastStars) {
            bestScore = score;
            bestIndex = i;
        }
    }

    if (bestIndex < 0 || bestIndex >= m_recommendCandidates.size()) {
        emit controlRecommended(false, tr("No frame with enough usable stars was found among the candidates."));
        return;
    }

    m_controlPath        = m_recommendCandidates[bestIndex];
    m_controlQuality     = results[bestIndex];
    m_controlRecommended = true;

    constexpr int kMinUsableStars = 50;
    if (m_controlQuality.usableStarCount < kMinUsableStars) {
        m_controlNote = ControlNote::BestHasFewStars;
    } else {
        m_controlNote = ControlNote::None;
    }

    emit controlChanged();
    emit controlRecommended(true, QString());
}

void FrameCullingService::onControlFinished()
{
    if (!m_analyzing || m_watcher->isCanceled()) return;
    m_controlQuality = m_watcher->result();
    m_analyzing = false;

    if (!m_controlQuality.valid) {
        m_controlNote = ControlNote::Unreadable;
        emit analyzingChanged();
        emit controlChanged();
        clearBatch();
        emit controlAnalyzed(false, controlWarning());
        return;
    }

    if (!controlValid()) {
        m_controlNote = ControlNote::TooFewStars;
        emit analyzingChanged();
        emit controlChanged();
        clearBatch();
        emit controlAnalyzed(false, controlWarning());
        return;
    }

    constexpr int kMinUsableStars = 50;
    if (m_controlQuality.usableStarCount < kMinUsableStars) {
        m_controlNote = ControlNote::HasFewStars;
    } else {
        m_controlNote = ControlNote::None;
    }

    emit analyzingChanged();
    emit controlChanged();
    emit controlAnalyzed(true, QString());
}

void FrameCullingService::analyzeBatch(const QStringList &candidatePaths,
                                       const QString &sensitivity,
                                       const QStringList &enabledMetrics,
                                       const QVariantMap &places)
{
    if (m_batchAnalyzing || m_recommending || m_analyzing
        || candidatePaths.isEmpty() || !controlValid())
        return;

    m_batchPlaces = placesOf(candidatePaths, places);
    setStopped(-1, 0);
    m_batchCandidates = candidatePaths;
    m_sensitivity     = sensitivity.isEmpty() ? QStringLiteral("balanced") : sensitivity;
    m_enabledMetrics  = enabledMetrics.isEmpty()
        ? QStringList{ "fwhm", "starcount", "brightness", "eccentricity", "noise" }
        : enabledMetrics;
    m_batchAnalyzing  = true;
    m_batchDone       = 0;
    m_batchTotal      = m_batchCandidates.size();
    emit batchAnalyzingChanged();
    emit batchProgress();

    QFuture<FrameQuality> future = QtConcurrent::mapped(&Workers::photos(), m_batchCandidates,
        [measured = m_measured](const QString &path) -> FrameQuality { return measured->of(path); });
    m_batchWatcher->setFuture(future);
}

void FrameCullingService::onBatchFinished()
{
    m_batchAnalyzing = false;
    emit batchAnalyzingChanged();
    if (m_batchWatcher->isCanceled()) {
        setStopped(m_batchDone, m_batchTotal);
        emit batchStopped();
        return;
    }

    const QList<FrameQuality> results = m_batchWatcher->future().results();

    m_batchResults.clear();
    m_passCount = m_borderlineCount = m_rejectCount = m_insufficientCount = m_unreadableCount = 0;
    QMap<QString, int> reasonCounts;

    const CullingThresholds thresholds = m_sensitivity == "custom"
        ? customThresholdsFrom(m_customThresholds)
        : thresholdsFor(m_sensitivity);

    const QList<Neighbours> nearby = compareNearby(results, m_batchPlaces);
    for (int i = 0; i < results.size() && i < m_batchCandidates.size(); ++i) {
        double stars = m_controlQuality.usableStarCount;
        double flux  = m_controlQuality.brightStarFlux;
        double noise = m_controlQuality.backgroundNoise;
        if (nearby[i].enough) {
            stars = nearby[i].stars;
            flux  = nearby[i].flux;
            noise = nearby[i].noise * nearby[i].flux;
        }
        m_batchResults.append(classifyFrame(m_batchCandidates[i], results[i], m_controlQuality,
                                            thresholds, m_enabledMetrics, stars, flux, noise));
    }
    keepSkyCovered(m_batchResults, results);

    m_keptForGaps = 0;
    for (const QVariant &value : std::as_const(m_batchResults)) {
        const QVariantMap frame = value.toMap();
        if (frame["keptForGap"].toBool()) ++m_keptForGaps;
        const QString cls = frame["classification"].toString();
        if (cls == "PASS")            m_passCount++;
        else if (cls == "BORDERLINE") m_borderlineCount++;
        else if (cls == "REJECT") {
            m_rejectCount++;
            const QString reason = frame["reasonSource"].toString();
            if (!reason.isEmpty()) reasonCounts[reason]++;
        } else {
            m_insufficientCount++;
            if (frame["unreadable"].toBool()) m_unreadableCount++;
        }
    }

    QList<QPair<QString, int>> sortedReasons;
    for (auto it = reasonCounts.constBegin(); it != reasonCounts.constEnd(); ++it)
        sortedReasons.append({ it.key(), it.value() });
    std::sort(sortedReasons.begin(), sortedReasons.end(),
              [](const QPair<QString, int> &a, const QPair<QString, int> &b) { return a.second > b.second; });

    m_rejectionReasons.clear();
    for (const auto &pair : sortedReasons) {
        QVariantMap reason;
        reason["label"]  = translated(pair.first);
        reason["source"] = pair.first;
        reason["count"]  = pair.second;
        m_rejectionReasons.append(reason);
    }

    emit batchProgress();
    emit batchResultsChanged();
}

void FrameCullingService::keepSkyCovered(QVariantList &frames, const QList<FrameQuality> &photos) const
{
    if (m_batchPlaces.size() != frames.size()) return;
    constexpr double kSpot = 0.15, kShare = 0.4;
    constexpr int kLeast = 3;

    QList<qsizetype> kept, rejected;
    for (qsizetype i = 0; i < frames.size(); ++i) {
        const QString found = frames.at(i).toMap().value("classification").toString();
        if (!m_batchPlaces.at(i).known) continue;
        if (found == "REJECT") rejected << i;
        else if (found != "INSUFFICIENT") kept << i;
    }
    const auto worth = [&](qsizetype i) {
        const FrameQuality &q = photos.at(i);
        return q.brightStarFlux / std::max(1e-9, q.backgroundNoise) / std::max(0.1, q.medianFwhm * (1.0 + q.medianEccentricity));
    };
    std::sort(rejected.begin(), rejected.end(), [&](qsizetype a, qsizetype b) { return worth(a) > worth(b); });
    const auto here = [&](qsizetype i, qsizetype j) {
        const Place &a = m_batchPlaces.at(i), &b = m_batchPlaces.at(j);
        return apart(a.ra, a.dec, b.ra, b.dec) <= kSpot;
    };
    for (const qsizetype i : std::as_const(rejected)) {
        const auto left = std::count_if(kept.cbegin(), kept.cend(), [&](qsizetype j) { return here(i, j); });
        const auto gone = std::count_if(rejected.cbegin(), rejected.cend(), [&](qsizetype j) {
            return here(i, j) && !frames.at(j).toMap().value("keptForGap").toBool(); });
        if (left >= std::max<double>(kLeast, kShare * double(left + gone))) continue;
        QVariantMap frame = frames.at(i).toMap();
        frame["classification"] = "BORDERLINE";
        frame["keptForGap"]     = true;
        frames[i] = frame;
        kept << i;
    }
}

void FrameCullingService::cancel()
{
    if (m_recommending) m_recWatcher->cancel();
    if (m_batchAnalyzing) m_batchWatcher->cancel();
    if (m_analyzing) {
        m_watcher->setFuture(QFuture<FrameQuality>());
        m_analyzing = false;
        m_controlPath = m_controlBefore;
        m_controlRecommended = m_recommendedBefore;
        emit analyzingChanged();
        emit controlChanged();
    }
}

void FrameCullingService::setStopped(int done, int total)
{
    m_stoppedAfter = done;
    m_stoppedOf = total;
    emit stoppedNoteChanged();
}

QString FrameCullingService::stoppedNote() const
{
    return m_stoppedAfter < 0 ? QString()
        : tr("Stopped after %1 of %2 photos. What was measured is remembered, so starting again carries on from there.")
              .arg(m_stoppedAfter).arg(m_stoppedOf);
}

QString FrameCullingService::controlWarning() const
{
    switch (m_controlNote) {
    case ControlNote::None:
        return {};
    case ControlNote::BestHasFewStars:
        return tr("The best candidate has only %1 usable stars. Consider a longer or better-focused frame.")
            .arg(m_controlQuality.usableStarCount);
    case ControlNote::TooFewStars:
        return tr("This photo has too few stars to compare with (%1 found, at least %2 needed). Choose another one.")
            .arg(m_controlQuality.usableStarCount).arg(kLeastStars);
    case ControlNote::Unreadable:
        return tr("Could not read star data from this image.");
    case ControlNote::HasFewStars:
        return tr("Only %1 usable stars detected. This may not be a suitable control image.")
            .arg(m_controlQuality.usableStarCount);
    }
    return {};
}

void FrameCullingService::retranslate()
{
    for (QVariant &value : m_batchResults) {
        QVariantMap frame = value.toMap();
        frame["primaryReason"] = translated(frame["reasonSource"].toString());
        QVariantList metrics = frame["metrics"].toList();
        for (QVariant &entry : metrics) {
            QVariantMap metric = entry.toMap();
            metric["key"] = translated(metric["source"].toString());
            entry = metric;
        }
        frame["metrics"] = metrics;
        value = frame;
    }
    for (QVariant &value : m_rejectionReasons) {
        QVariantMap reason = value.toMap();
        reason["label"] = translated(reason["source"].toString());
        value = reason;
    }
    emit controlChanged();
    emit batchResultsChanged();
    emit stoppedNoteChanged();
}

void FrameCullingService::setFrameDecision(int index, const QString &decision)
{
    if (index < 0 || index >= m_batchResults.size())
        return;
    QVariantMap frame = m_batchResults[index].toMap();
    frame["decision"] = decision;
    m_batchResults[index] = frame;
    emit batchResultsChanged();
}

void FrameCullingService::clearBatch()
{
    if (m_batchAnalyzing)
        return;
    m_batchCandidates.clear();
    m_batchResults.clear();
    m_rejectionReasons.clear();
    m_passCount = 0;
    m_borderlineCount = 0;
    m_rejectCount = 0;
    m_insufficientCount = 0;
    m_unreadableCount = 0;
    m_keptForGaps = 0;
    emit batchResultsChanged();
}

void FrameCullingService::setRejectUnclear(bool on)
{
    if (m_rejectUnclear == on) return;
    m_rejectUnclear = on;
    emit batchResultsChanged();
}

int FrameCullingService::rejectionCount() const
{
    return rejectionPaths().size();
}

QStringList FrameCullingService::rejectionPaths() const
{
    QStringList paths;
    for (const QVariant &value : m_batchResults) {
        const QVariantMap frame = value.toMap();
        const QString decision = frame["decision"].toString();
        const QString found = frame["classification"].toString();
        if (decision == "reject"
            || (decision == "auto" && (found == "REJECT" || (m_rejectUnclear && found == "INSUFFICIENT"))))
            paths.append(frame["path"].toString());
    }
    return paths;
}

QStringList FrameCullingService::unrejectionPaths() const
{
    QStringList paths;
    for (const QVariant &value : m_batchResults) {
        const QVariantMap frame = value.toMap();
        if (frame["decision"].toString() == "keep"
            && frame["classification"].toString() == "REJECT")
            paths.append(frame["path"].toString());
    }
    return paths;
}

void FrameCullingService::setCustomThresholds(const QVariantMap &thresholds)
{
    m_customThresholds = thresholds;
}

QVariantList FrameCullingService::thresholdTable(const QString &sensitivity) const
{
    const CullingThresholds t = thresholdsFor(sensitivity);

    auto pct     = [](double v) { return QString::number(qRound(v * 100.0)); };
    auto devHigh = [](double v) { return "+" + QString::number(qRound(v * 100.0)) + "%"; };

    QVariantList table;
    auto row = [&](const QString &label, const QString &value, const QString &reject) {
        QVariantMap m;
        m["label"]  = label;
        m["value"]  = value;
        m["reject"] = reject;
        table.append(m);
    };

    const QString below = tr("reject < %1%");
    const QString above = tr("reject > %1%");

    row(tr("Star Count"),      "≥ " + pct(t.starPass) + "%",
                               below.arg(pct(t.starReject)));
    row(tr("Star Brightness"), "≥ " + pct(t.fluxLow) + "%",
                               below.arg(pct(t.fluxReject)));
    row(tr("FWHM"),            "≤ " + devHigh(t.fwhmPass),
                               above.arg("+" + pct(t.fwhmReject)));
    row(tr("Eccentricity"),    "≤ " + devHigh(t.eccPass),
                               above.arg("+" + pct(t.eccReject)));
    row(tr("Noise"),           "≤ " + devHigh(t.noisePass),
                               above.arg("+" + pct(t.noiseReject)));
    return table;
}
