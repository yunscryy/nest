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
    Q_PROPERTY(qreal volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(QVariantList values READ values NOTIFY valuesChanged)
    Q_PROPERTY(QAudioBufferOutput* output READ output NOTIFY outputChanged)

public:
    static constexpr int kBarCount = 45;
    static constexpr int kFftSize = 2048;

    explicit AudioSpectrum(QObject* parent = nullptr);
    ~AudioSpectrum() override;

    [[nodiscard]] int barCount() const { return kBarCount; }
    [[nodiscard]] bool active() const { return m_active; }
    void setActive(bool active);
    [[nodiscard]] bool playing() const { return m_playing; }
    void setPlaying(bool playing);
    [[nodiscard]] qreal volume() const { return m_volume; }
    void setVolume(qreal volume);
    [[nodiscard]] QVariantList values() const;
    [[nodiscard]] QAudioBufferOutput* output() const { return m_output; }
    [[nodiscard]] const std::array<qreal, kBarCount>& rawBars() const { return m_bars; }
    Q_INVOKABLE QAudioBufferOutput* ensureOutput();
    Q_INVOKABLE void releaseOutput();

signals:
    void activeChanged();
    void playingChanged();
    void volumeChanged();
    void valuesChanged();
    void outputChanged();

private slots:
    void onAudioBufferReceived(const QAudioBuffer& buffer);
    void onDecayTick();

private:
    QAudioBufferOutput* m_output = nullptr;
    QTimer m_decayTimer;
    std::array<qreal, kBarCount> m_bars{};
    std::array<qreal, kBarCount> m_targets{};
    std::array<qreal, kBarCount> m_halfSpec{};
    std::array<double, kFftSize> m_hannWindow{};
    std::vector<double> m_ringBuf;
    int m_ringPos = 0;
    int m_ringFilled = 0;
    std::vector<std::complex<double>> m_fftBuf;
    int m_cachedSampleRate = 0;
    std::array<std::pair<int, int>, 23> m_binRanges{};
    std::array<double, 23> m_bandBwBins{};
    std::array<double, 23> m_bandAvg{};
    double m_agcGain = 1.0;
    bool m_active = false;
    bool m_playing = false;
    qreal m_volume = 1.0;
    qint64 m_lastBufferMs = 0;
    qint64 m_lastTickMs = 0;
};

} // namespace nest::core
