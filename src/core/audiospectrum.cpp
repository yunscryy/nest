#include "audiospectrum.hpp"

#include <qaudioformat.h>
#include <qdatetime.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>
#include <vector>

namespace nest::core {

namespace {

constexpr int kUniqueBands = (AudioSpectrum::kBarCount + 1) / 2; // 23 mirrored bands around circle

void fftInPlace(std::vector<std::complex<double>>& a) {
    const int n = static_cast<int>(a.size());
    for (int i = 1, j = 0; i < n; ++i) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(a[i], a[j]);
    }
    for (int len = 2; len <= n; len <<= 1) {
        const double ang = -2.0 * std::numbers::pi / static_cast<double>(len);
        const std::complex<double> wlen(std::cos(ang), std::sin(ang));
        for (int i = 0; i < n; i += len) {
            std::complex<double> w(1.0, 0.0);
            for (int j = 0; j < len / 2; ++j) {
                const auto u = a[i + j];
                const auto v = a[i + j + len / 2] * w;
                a[i + j] = u + v;
                a[i + j + len / 2] = u - v;
                w *= wlen;
            }
        }
    }
}

} // namespace

AudioSpectrum::AudioSpectrum(QObject* parent)
    : QObject(parent)
    , m_ringBuf(kFftSize, 0.0)
    , m_fftBuf(kFftSize) {
    m_bars.fill(0.015);
    m_targets.fill(0.015);
    m_halfSpec.fill(0.015);
    m_bandAvg.fill(0.0);
    for (int i = 0; i < kFftSize; ++i)
        m_hannWindow[static_cast<size_t>(i)] = 0.5 * (1.0 - std::cos(2.0 * std::numbers::pi * i / (kFftSize - 1)));

    // 60 Hz dt-compensated smoothing tick
    m_decayTimer.setInterval(16);
    connect(&m_decayTimer, &QTimer::timeout, this, &AudioSpectrum::onDecayTick);
}

AudioSpectrum::~AudioSpectrum() {
    releaseOutput();
}

QAudioBufferOutput* AudioSpectrum::ensureOutput() {
    if (!m_output) {
        m_output = new QAudioBufferOutput(this);
        connect(m_output, &QAudioBufferOutput::audioBufferReceived,
            this, &AudioSpectrum::onAudioBufferReceived);
        emit outputChanged();
    }
    return m_output;
}

void AudioSpectrum::releaseOutput() {
    if (!m_output)
        return;
    QAudioBufferOutput* doomed = m_output;
    m_output = nullptr;
    disconnect(doomed, nullptr, this, nullptr);
    emit outputChanged();
    // Work around Qt 6.12.1 bug where QMediaPlayer::setAudioBufferOutput(nullptr)
    // leaves oldOutput's back-pointer dangling and ~QMediaPlayer() never clears it:
    // delete synchronously while QMediaPlayer is still alive.
    delete doomed;
}

void AudioSpectrum::setActive(bool active) {
    if (m_active == active)
        return;
    m_active = active;
    if (m_active) {
        ensureOutput();
        m_lastTickMs = QDateTime::currentMSecsSinceEpoch();
        m_decayTimer.start();
    } else {
        m_decayTimer.stop();
        m_ringPos = 0;
        m_ringFilled = 0;
        m_agcGain = 1.0;
        m_bandAvg.fill(0.0);
        m_bars.fill(0.015);
        m_targets.fill(0.015);
        m_halfSpec.fill(0.015);
        emit valuesChanged();
        releaseOutput();
    }
    emit activeChanged();
}

void AudioSpectrum::setPlaying(bool playing) {
    if (m_playing == playing)
        return;
    m_playing = playing;
    emit playingChanged();
}

void AudioSpectrum::setVolume(qreal volume) {
    const qreal clamped = std::clamp<qreal>(volume, 0.0, 1.0);
    if (qFuzzyCompare(1.0 + m_volume, 1.0 + clamped))
        return;
    m_volume = clamped;
    emit volumeChanged();
}

QVariantList AudioSpectrum::values() const {
    QVariantList list;
    list.reserve(kBarCount);
    for (int i = 0; i < kBarCount; ++i)
        list.append(m_bars[static_cast<size_t>(i)]);
    return list;
}

void AudioSpectrum::onAudioBufferReceived(const QAudioBuffer& buffer) {
    if (!m_active || !buffer.isValid() || buffer.frameCount() <= 0)
        return;

    // Append contiguous mono PCM samples into ring buffer (no striding/aliasing!)
    const QAudioFormat fmt = buffer.format();
    const int ch = std::max(1, fmt.channelCount());
    const int frames = buffer.frameCount();

    auto pushSample = [this](double sample) {
        m_ringBuf[static_cast<size_t>(m_ringPos)] = sample;
        m_ringPos = (m_ringPos + 1) % kFftSize;
        if (m_ringFilled < kFftSize)
            ++m_ringFilled;
    };

    switch (fmt.sampleFormat()) {
    case QAudioFormat::Float: {
        const auto* data = buffer.constData<float>();
        for (int f = 0; f < frames; ++f) {
            double sum = 0.0;
            for (int c = 0; c < ch; ++c)
                sum += static_cast<double>(data[f * ch + c]);
            pushSample(sum / ch);
        }
        break;
    }
    case QAudioFormat::Int16: {
        const auto* data = buffer.constData<qint16>();
        for (int f = 0; f < frames; ++f) {
            double sum = 0.0;
            for (int c = 0; c < ch; ++c)
                sum += static_cast<double>(data[f * ch + c]) / 32768.0;
            pushSample(sum / ch);
        }
        break;
    }
    case QAudioFormat::Int32: {
        const auto* data = buffer.constData<qint32>();
        for (int f = 0; f < frames; ++f) {
            double sum = 0.0;
            for (int c = 0; c < ch; ++c)
                sum += static_cast<double>(data[f * ch + c]) / 2147483648.0;
            pushSample(sum / ch);
        }
        break;
    }
    case QAudioFormat::UInt8: {
        const auto* data = buffer.constData<quint8>();
        for (int f = 0; f < frames; ++f) {
            double sum = 0.0;
            for (int c = 0; c < ch; ++c)
                sum += (static_cast<double>(data[f * ch + c]) - 128.0) / 128.0;
            pushSample(sum / ch);
        }
        break;
    }
    default:
        return;
    }

    if (m_ringFilled < kFftSize / 4)
        return;

    // Window the latest kFftSize contiguous samples
    for (int i = 0; i < kFftSize; ++i) {
        const int ringIdx = (m_ringPos + i) % kFftSize;
        m_fftBuf[static_cast<size_t>(i)] = std::complex<double>(
            m_ringBuf[static_cast<size_t>(ringIdx)] * m_hannWindow[static_cast<size_t>(i)], 0.0);
    }
    fftInPlace(m_fftBuf);

    const int sampleRate = std::max(8000, fmt.sampleRate());
    if (sampleRate != m_cachedSampleRate) {
        m_cachedSampleRate = sampleRate;
        const double binHz = static_cast<double>(sampleRate) / static_cast<double>(kFftSize);
        const double fMin = 50.0;
        const double fMax = std::min(10000.0, static_cast<double>(sampleRate) * 0.45);
        const double logRatio = std::log(fMax / fMin);
        for (int b = 0; b < kUniqueBands; ++b) {
            const double t0 = static_cast<double>(b) / kUniqueBands;
            const double t1 = static_cast<double>(b + 1) / kUniqueBands;
            const double hz0 = fMin * std::exp(t0 * logRatio);
            const double hz1 = fMin * std::exp(t1 * logRatio);
            const int bin0 = std::clamp(static_cast<int>(std::floor(hz0 / binHz)), 1, kFftSize / 2 - 1);
            const int bin1 = std::clamp(static_cast<int>(std::ceil(hz1 / binHz)), bin0, kFftSize / 2 - 1);
            m_binRanges[static_cast<size_t>(b)] = { bin0, bin1 };
            m_bandBwBins[static_cast<size_t>(b)] = std::max(0.25, (hz1 - hz0) / binHz);
        }
    }

    // Band energy: pink-noise-flat scaling + gentle mid/high presence EQ
    std::array<double, kUniqueBands> bandRaw{};
    double meanAll = 0.0;
    for (int b = 0; b < kUniqueBands; ++b) {
        const double t = static_cast<double>(b) / std::max(1, kUniqueBands - 1);
        const auto [bin0, bin1] = m_binRanges[static_cast<size_t>(b)];
        double sumSq = 0.0;
        int cnt = 0;
        for (int k = bin0; k <= bin1; ++k) {
            const double m = std::abs(m_fftBuf[static_cast<size_t>(k)]);
            sumSq += m * m;
            ++cnt;
        }
        const double meanPow = (cnt > 0) ? (sumSq / cnt) : 0.0;
        const double pinkFlat = std::sqrt(meanPow * m_bandBwBins[static_cast<size_t>(b)]) / (kFftSize * 0.035);
        const double eq = 1.0 + 0.20 * t;
        bandRaw[static_cast<size_t>(b)] = pinkFlat * eq;
        meanAll += bandRaw[static_cast<size_t>(b)];
    }
    meanAll /= static_cast<double>(kUniqueBands);

    // Mild slow per-band leveling so overdriven bass doesn't starve mids/highs
    std::array<double, kUniqueBands> bandEnergy{};
    if (meanAll > 0.012) {
        double avgAll = 0.0;
        for (int b = 0; b < kUniqueBands; ++b) {
            const size_t idx = static_cast<size_t>(b);
            m_bandAvg[idx] = (m_bandAvg[idx] <= 1e-6)
                ? bandRaw[idx]
                : (m_bandAvg[idx] + (bandRaw[idx] - m_bandAvg[idx]) * 0.018);
            avgAll += m_bandAvg[idx];
        }
        avgAll /= static_cast<double>(kUniqueBands);
        for (int b = 0; b < kUniqueBands; ++b) {
            const size_t idx = static_cast<size_t>(b);
            const double bandRef = std::max(m_bandAvg[idx], avgAll * 0.45);
            const double adapt = std::clamp(std::pow(avgAll / bandRef, 0.30), 0.62, 1.32);
            bandEnergy[idx] = bandRaw[idx] * adapt;
        }
    } else {
        bandEnergy = bandRaw;
    }

    // Robust percentile AGC (ignores top 3 overdriven bass outliers)
    std::array<double, kUniqueBands> sorted = bandEnergy;
    std::sort(sorted.begin(), sorted.end());
    const double framePeak = sorted[kUniqueBands - 1];
    double upperMean = 0.0;
    for (int i = 13; i <= 19; ++i)
        upperMean += sorted[static_cast<size_t>(i)];
    upperMean /= 7.0;
    const double agcRef = std::max(upperMean, framePeak * 0.28);

    if (agcRef > 0.012) {
        const double desiredGain = std::clamp(0.72 / agcRef, 0.20, 4.5);
        const double rate = (desiredGain < m_agcGain) ? 0.14 : 0.025;
        m_agcGain = m_agcGain + (desiredGain - m_agcGain) * rate;
    }

    // Soft-knee saturation + slight bass accent
    std::array<qreal, kUniqueBands> shaped{};
    for (int b = 0; b < kUniqueBands; ++b) {
        const double t = static_cast<double>(b) / std::max(1, kUniqueBands - 1);
        const double scaled = std::max(0.0, bandEnergy[static_cast<size_t>(b)] * m_agcGain);
        const double bassAccent = 1.0 + 0.28 * std::exp(-t * 3.5);
        const double shapedVal = std::tanh(std::pow(scaled * bassAccent, 0.72) * 1.22);
        shaped[static_cast<size_t>(b)] = std::clamp(shapedVal, 0.015, 1.0);
    }

    // Symmetrical mirrored radial layout (zero 3-6 o'clock bias and zero seam cliff!)
    // Center band (bass) sits at the bottom-center (12/6 o'clock symmetry), tapering smoothly to highs on opposite side
    std::array<qreal, kBarCount> mirrored{};
    for (int i = 0; i < kUniqueBands; ++i) {
        mirrored[static_cast<size_t>(i)] = shaped[static_cast<size_t>(i)];
        const int mirrorIdx = kBarCount - 1 - i;
        if (mirrorIdx != i)
            mirrored[static_cast<size_t>(mirrorIdx)] = shaped[static_cast<size_t>(i)];
    }

    // Circular two-pass Monstercat filter (tighter carry keeps mid/high detail crisp)
    std::array<qreal, kBarCount> monster = mirrored;
    constexpr qreal kMonstercatCarry = 0.56;
    qreal carry = 0.0;
    for (int step = 0; step < 2 * kBarCount; ++step) {
        const size_t idx = static_cast<size_t>(step % kBarCount);
        carry = std::max(mirrored[idx], carry * kMonstercatCarry);
        monster[idx] = std::max(monster[idx], carry);
    }
    carry = 0.0;
    for (int step = 0; step < 2 * kBarCount; ++step) {
        const size_t idx = static_cast<size_t>((kBarCount - 1 - (step % kBarCount) + kBarCount) % kBarCount);
        carry = std::max(mirrored[idx], carry * kMonstercatCarry);
        monster[idx] = std::max(monster[idx], carry);
    }

    // Light circular 3-tap spatial smoothing across neighbor bars
    for (int i = 0; i < kBarCount; ++i) {
        const qreal prev = monster[static_cast<size_t>((i + kBarCount - 1) % kBarCount)];
        const qreal cur = monster[static_cast<size_t>(i)];
        const qreal next = monster[static_cast<size_t>((i + 1) % kBarCount)];
        m_targets[static_cast<size_t>(i)] = prev * 0.18 + cur * 0.64 + next * 0.18;
    }

    m_lastBufferMs = QDateTime::currentMSecsSinceEpoch();
}

void AudioSpectrum::onDecayTick() {
    if (!m_active)
        return;

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const double dt = (m_lastTickMs > 0) ? std::clamp((now - m_lastTickMs) / 1000.0, 0.004, 0.05) : (1.0 / 60.0);
    m_lastTickMs = now;

    const bool stale = (now - m_lastBufferMs) > 140;
    const double staleDecay = std::exp(-dt * 7.5);
    const double attackAlpha = 1.0 - std::exp(-dt * 18.0);
    const double releaseAlpha = 1.0 - std::exp(-dt * 7.5);
    const qreal volScale = (m_volume <= 0.001) ? 0.0 : std::pow(m_volume, 0.80);
    bool changed = false;

    for (int i = 0; i < kBarCount; ++i) {
        const size_t idx = static_cast<size_t>(i);
        if (stale && m_targets[idx] > 0.015)
            m_targets[idx] = std::max<qreal>(0.015, m_targets[idx] * staleDecay);
        const qreal cur = m_bars[idx];
        const qreal tgt = 0.015 + (m_targets[idx] - 0.015) * volScale;
        const double alpha = (tgt > cur) ? attackAlpha : releaseAlpha;
        const qreal next = std::clamp<qreal>(cur + (tgt - cur) * alpha, 0.015, 1.0);
        if (std::abs(next - cur) > 0.0004) {
            m_bars[idx] = next;
            changed = true;
        } else if (cur > 0.015 && tgt <= 0.016) {
            m_bars[idx] = 0.015;
            changed = true;
        }
    }

    if (changed)
        emit valuesChanged();
}

} // namespace nest::core
