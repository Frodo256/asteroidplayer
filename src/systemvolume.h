#ifndef SYSTEMVOLUME_H
#define SYSTEMVOLUME_H

#include <QDBusConnection>
#include <QObject>

class QDBusInterface;

class SystemVolume : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int volume READ volume WRITE setVolume NOTIFY volumeChanged)

public:
    explicit SystemVolume(QObject *parent = nullptr);

    int volume() const;

public slots:
    void setVolume(int volume);
    void increaseVolume();
    void decreaseVolume();

signals:
    void volumeChanged();

private slots:
    void onStepsUpdated(uint stepCount, uint currentStep);

private:
    QString resolvePulseAudioBusAddress() const;
    void updateFromSteps(uint stepCount, uint currentStep);

    QDBusInterface *m_interface = nullptr;
    QDBusConnection m_connection;
    int m_volume = 0;
    uint m_maxStep = 0;
    uint m_currentStep = 0;
};

#endif
