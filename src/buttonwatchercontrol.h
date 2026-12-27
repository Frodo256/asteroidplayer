#ifndef BUTTONWATCHERCONTROL_H
#define BUTTONWATCHERCONTROL_H

#include <QDBusConnection>
#include <QObject>

class PlayerManager;
class QDBusServiceWatcher;

// Subscribes to the system-wide org.asteroidos.ButtonWatcher service while
// asteroidplayer is running and maps lower-button gestures to playback:
//   single press -> play/pause
//   double press -> previous track
//   long press   -> next track
class ButtonWatcherControl : public QObject
{
    Q_OBJECT

public:
    explicit ButtonWatcherControl(PlayerManager *player, QObject *parent = nullptr);
    ~ButtonWatcherControl() override;

private slots:
    void onSinglePress();
    void onDoublePress();
    void onLongPress();
    void connectSignals();

private:
    void disconnectSignals();

    PlayerManager *m_player = nullptr;
    QDBusConnection m_connection;
    QDBusServiceWatcher *m_serviceWatcher = nullptr;
    bool m_connected = false;
};

#endif // BUTTONWATCHERCONTROL_H
