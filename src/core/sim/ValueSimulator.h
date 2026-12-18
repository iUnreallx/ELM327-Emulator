#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QRandomGenerator>
#include <QSet>
#include <QTimer>
#include <QVariantMap>
#include <functional>

/// Как меняются значения PID Mode 01 со временем.
///
///  Manual — стоят, пока их не подвинут; сценарии переходят плавно.
///  Random — каждый параметр сам плавно уходит к случайной цели в своих пределах.
///  Drive  — связанная поездка: скорость задаёт обороты, нагрузку, дроссель,
///           MAF, MAP, расход; растут пробег и время работы мотора.
///
/// Пределы (min/max) задаются для каждого PID; по умолчанию — диапазон SAE.
/// Значения читаются и пишутся через колбеки (в приложении это EcuModel).
class ValueSimulator : public QObject {
    Q_OBJECT
    Q_PROPERTY(int mode READ mode WRITE setMode NOTIFY modeChanged)
    /// Время плавного перехода к сценарию и к новой случайной цели, мс (0 — сразу).
    Q_PROPERTY(int transitionMs READ transitionMs WRITE setTransitionMs NOTIFY transitionMsChanged)
    /// Есть ли PID с пределами уже диапазона SAE.
    Q_PROPERTY(bool hasCustomRanges READ hasCustomRanges NOTIFY rangesChanged)

public:
    enum Mode { Manual = 0, Random = 1, Drive = 2 };
    Q_ENUM(Mode)

    using Getter = std::function<double(int pid)>;
    using Setter = std::function<void(int pid, double value)>;

    explicit ValueSimulator(QObject* parent = nullptr);

    void setAccess(Getter getter, Setter setter);
    /// PID, которые есть у машины и которые можно менять.
    void setPids(const QList<int>& pids);
    QList<int> pids() const { return m_pids; }

    int mode() const { return m_mode; }
    void setMode(int mode);
    int transitionMs() const { return m_transitionMs; }
    void setTransitionMs(int ms);

    /// { min, max, sae_min, sae_max, custom }
    Q_INVOKABLE QVariantMap range(int pid) const;
    Q_INVOKABLE void setRange(int pid, double min, double max);
    Q_INVOKABLE void resetRange(int pid);
    Q_INVOKABLE void resetRanges();
    bool hasCustomRanges() const { return !m_ranges.isEmpty(); }
    double rangeMin(int pid) const;
    double rangeMax(int pid) const;
    /// Все свои пределы: { "0D": [0, 120], ... } — для сохранения.
    QVariantMap customRanges() const;
    void setCustomRanges(const QVariantMap& ranges);

    /// Плавно привести значения к целям. Ключи: PID ("0D", 13), ключ таблицы
    /// ("speed") или имя свойства EcuModel ("coolantTemp", "throttlePosition").
    Q_INVOKABLE void glideTo(const QVariantMap& targets);
    /// Пользователь сам двинул значение: перестать вести его к цели.
    Q_INVOKABLE void cancelGlide(int pid);
    bool gliding() const { return !m_glides.isEmpty(); }

    /// Шаг симуляции (таймер вызывает сам; тесты — напрямую).
    void tick(int ms);
    /// Для тестов: повторяемая последовательность и без таймера.
    void setSeed(quint32 seed) { m_random.seed(seed); }
    void setTimerEnabled(bool on);

    static int pidFromKey(const QVariant& key);

signals:
    void modeChanged();
    void transitionMsChanged();
    void rangesChanged();

private:
    struct Glide {
        double from = 0;
        double to = 0;
        int elapsed = 0;
        int duration = 0;
    };

    double get(int pid) const;
    void set(int pid, double value);
    void startGlide(int pid, double target, int duration);
    void stepGlides(int ms);
    void stepRandom(int ms);
    void stepDrive(int ms);
    bool animated(int pid) const;
    void updateTimer();

    Getter m_get;
    Setter m_set;
    QList<int> m_pids;
    int m_mode = Manual;
    int m_transitionMs = 1200;
    QHash<int, QPair<double, double>> m_ranges;
    QHash<int, Glide> m_glides;
    QHash<int, int> m_nextRandom;   ///< мс до новой случайной цели
    double m_driveT = 0;
    double m_runTime = 0;
    double m_distance = 0;
    QRandomGenerator m_random{QRandomGenerator::securelySeeded()};
    QTimer m_timer;
    QElapsedTimer m_clock;
    bool m_timerEnabled = true;
};
