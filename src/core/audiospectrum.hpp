#pragma once

#include <qaudiobuffer.h>
#include <qaudiobufferoutput.h>
#include <qobject.h>
#include <qqmlintegration.h>
#include <qtimer.h>
#include <qvariant.h>

#include <array>
#include <complex>
#include <vector>

namespace nest::core {

class AudioSpectrum : public QObject {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(int barCount READ barCount CONSTANT)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(bool playing READ playing WRITE setPlaying NOTIFY playingChanged)
    Q_PROPERTY(QVariantList values READ values NOTIFY valuesChanged)

public:
    static constexpr int kBarCount = 45;

    explicit AudioSpectrum(QObject* parent = nullptr);

    [[nodiscard]] int barCount() const { return kBarCount; }
    [[nodiscard]] bool active() const { return m_active; }
    void setActive(bool active);
    [[nodiscard]] bool playing() const { return m_playing; }
    void setPlaying(bool playing);
    [[nodiscard]] QVariantList values() const;
    [[nodiscard]] const std::array<qreal, kBarCount>& rawBars() const { return m_bars; }
    Q_INVOKABLE QAudioBufferOutput* ensureOutput();
    Q_INVOKABLE void releaseOutput();

signals:
    void activeChanged();
    void playingChanged();
    void valuesChanged();

private slots:
    void onAudioBufferReceived(const QAudioBuffer& buffer);
    void onDecayTick();

private:
    QAudioBufferOutput* m_output = nullptr;
    QTimer m_decayTimer;
    std::array<qreal, kBarCount> m_bars{};
    std::array<qreal, kBarCount> m_targets{};
    std::array<double, 512> m_hannWindow{};
    std::array<std::pair<int, int>, kBarCount> m_binRanges{};
    int m_cachedSampleRate = 0;
    std::vector<double> m_monoBuf;
    std::vector<std::complex<double>> m_fftBuf;
    bool m_active = false;
    bool m_playing = false;
    qint64 m_lastBufferMs = 0;
};

} // namespace nest::core
