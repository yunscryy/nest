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

constexpr int kFftSize = 512;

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

void extractMonoSamples(const QAudioBuffer& buffer, std::vector<double>& out) {
    const QAudioFormat fmt = buffer.format();
    const int ch = std::max(1, fmt.channelCount());
    const int frames = buffer.frameCount();
    if (frames <= 0)
        return;

    const int take = std::min(frames, kFftSize);
    const int stride = std::max(1, frames / take);
    std::fill(out.begin(), out.end(), 0.0);
    int written = 0;

    switch (fmt.sampleFormat()) {
    case QAudioFormat::Float: {
        const auto* data = buffer.constData<float>();
        for (int f = 0; f < frames && written < kFftSize; f += stride) {
            double sum = 0.0;
            for (int c = 0; c < ch; ++c)
                sum += static_cast<double>(data[f * ch + c]);
            out[written++] = sum / ch;
        }
        break;
    }
    case QAudioFormat::Int16: {
        const auto* data = buffer.constData<qint16>();
        for (int f = 0; f < frames && written < kFftSize; f += stride) {
            double sum = 0.0;
            for (int c = 0; c < ch; ++c)
                sum += static_cast<double>(data[f * ch + c]) / 32768.0;
            out[written++] = sum / ch;
        }
        break;
    }
    case QAudioFormat::Int32: {
        const auto* data = buffer.constData<qint32>();
        for (int f = 0; f < frames && written < kFftSize; f += stride) {
            double sum = 0.0;
            for (int c = 0; c < ch; ++c)
                sum += static_cast<double>(data[f * ch + c]) / 2147483648.0;
            out[written++] = sum / ch;
        }
        break;
    }
    case QAudioFormat::UInt8: {
        const auto* data = buffer.constData<quint8>();
        for (int f = 0; f < frames && written < kFftSize; f += stride) {
            double sum = 0.0;
            for (int c = 0; c < ch; ++c)
                sum += (static_cast<double>(data[f * ch + c]) - 128.0) / 128.0;
            out[written++] = sum / ch;
        }
        break;
    }
    default:
        break;
    }
}

} // namespace

AudioSpectrum::AudioSpectrum(QObject* parent)
    : QObject(parent)
    , m_monoBuf(kFftSize, 0.0)
    , m_fftBuf(kFftSize) {
    m_bars.fill(0.01);
    m_targets.fill(0.01);
    for (int i = 0; i < kFftSize; ++i)
        m_hannWindow[static_cast<size_t>(i)] = 0.5 * (1.0 - std::cos(2.0 * std::numbers::pi * i / (kFftSize - 1)));

    m_decayTimer.setInterval(30);
    connect(&m_decayTimer, &QTimer::timeout, this, &AudioSpectrum::onDecayTick);
}

QAudioBufferOutput* AudioSpectrum::ensureOutput() {
    if (!m_output) {
        m_output = new QAudioBufferOutput(this);
        connect(m_output, &QAudioBufferOutput::audioBufferReceived,
            this, &AudioSpectrum::onAudioBufferReceived);
    }
    return m_output;
}

void AudioSpectrum::releaseOutput() {
    if (!m_output)
        return;
    disconnect(m_output, nullptr, this, nullptr);
    m_output->deleteLater();
    m_output = nullptr;
}

void AudioSpectrum::setActive(bool active) {
    if (m_active == active)
        return;
    m_active = active;
    if (m_active) {
        m_decayTimer.start();
    } else {
        m_decayTimer.stop();
        m_bars.fill(0.01);
        m_targets.fill(0.01);
        emit valuesChanged();
    }
    emit activeChanged();
}

void AudioSpectrum::setPlaying(bool playing) {
    if (m_playing == playing)
        return;
    m_playing = playing;
    emit playingChanged();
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

    extractMonoSamples(buffer, m_monoBuf);

    for (int i = 0; i < kFftSize; ++i) {
        const size_t idx = static_cast<size_t>(i);
        m_fftBuf[idx] = std::complex<double>(m_monoBuf[idx] * m_hannWindow[idx], 0.0);
    }
    fftInPlace(m_fftBuf);

    const int sampleRate = std::max(8000, buffer.format().sampleRate());
    if (sampleRate != m_cachedSampleRate) {
        m_cachedSampleRate = sampleRate;
        const double binHz = static_cast<double>(sampleRate) / static_cast<double>(kFftSize);
        const double fMin = 45.0;
        const double fMax = std::min(14000.0, static_cast<double>(sampleRate) * 0.45);
        const double logRatio = std::log(fMax / fMin);
        for (int b = 0; b < kBarCount; ++b) {
            const double t0 = static_cast<double>(b) / kBarCount;
            const double t1 = static_cast<double>(b + 1) / kBarCount;
            const double hz0 = fMin * std::exp(t0 * logRatio);
            const double hz1 = fMin * std::exp(t1 * logRatio);
            const int bin0 = std::clamp(static_cast<int>(std::floor(hz0 / binHz)), 1, kFftSize / 2 - 1);
            const int bin1 = std::clamp(static_cast<int>(std::ceil(hz1 / binHz)), bin0, kFftSize / 2 - 1);
            m_binRanges[static_cast<size_t>(b)] = { bin0, bin1 };
        }
    }

    for (int b = 0; b < kBarCount; ++b) {
        const double t0 = static_cast<double>(b) / kBarCount;
        const auto [bin0, bin1] = m_binRanges[static_cast<size_t>(b)];

        double mag = 0.0;
        for (int k = bin0; k <= bin1; ++k)
            mag = std::max(mag, std::abs(m_fftBuf[static_cast<size_t>(k)]));

        // Gentle treble pre-emphasis and compression for CAVA-like visual balance
        const double norm = (mag / (kFftSize * 0.25)) * (0.75 + 0.85 * t0);
        const double val = std::clamp(std::pow(norm, 0.55), 0.01, 1.0);
        m_targets[static_cast<size_t>(b)] = val;
    }

    m_lastBufferMs = QDateTime::currentMSecsSinceEpoch();
}

void AudioSpectrum::onDecayTick() {
    if (!m_active)
        return;

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qint64 ageMs = now - m_lastBufferMs;
    const bool stale = ageMs > 120;
    bool changed = false;

    for (int i = 0; i < kBarCount; ++i) {
        const size_t idx = static_cast<size_t>(i);
        if (stale && m_targets[idx] > 0.01)
            m_targets[idx] = std::max(0.01, m_targets[idx] * 0.72);
        const qreal cur = m_bars[idx];
        const qreal tgt = m_targets[idx];
        const qreal next = (tgt > cur)
            ? (cur + (tgt - cur) * 0.58)
            : std::max(0.01, cur * 0.84 + tgt * 0.16);
        if (std::abs(next - cur) > 0.0002) {
            m_bars[idx] = next;
            changed = true;
        } else if (cur > 0.01 && tgt <= 0.011) {
            m_bars[idx] = 0.01;
            changed = true;
        }
    }

    if (changed)
        emit valuesChanged();
}

} // namespace nest::core
