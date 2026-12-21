#ifndef CONFIGMANAGER_H
#define CONFIGMANAGER_H

#include <QObject>
#include <QSettings>
#include <QString>
#include <QStringList>
#include <QVector>

class ConfigManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString serverUrl READ serverUrl CONSTANT)
    Q_PROPERTY(QString apiToken READ apiToken CONSTANT)
    Q_PROPERTY(QVector<double> eqBands READ eqBands CONSTANT)
    Q_PROPERTY(QVector<double> speakerEqBands READ speakerEqBands CONSTANT)
    Q_PROPERTY(QVector<double> bluetoothEqBands READ bluetoothEqBands CONSTANT)
    Q_PROPERTY(QString configPath READ configPath CONSTANT)

public:
    explicit ConfigManager(QObject *parent = nullptr);

    QString serverUrl() const;
    QString apiToken() const;
    QVector<double> eqBands() const;
    QVector<double> speakerEqBands() const;
    QVector<double> bluetoothEqBands() const;
    QString configPath() const;

    static constexpr int EqBandCount = 10;
    static double clampEqValue(double value);

private:
    void load();
    QVector<double> parseEqBands(const QSettings &settings, const QStringList &keys, const QVector<double> &fallback) const;
    QString resolveConfigPath() const;

    QString m_serverUrl;
    QString m_apiToken;
    QVector<double> m_eqBands;
    QVector<double> m_speakerEqBands;
    QVector<double> m_bluetoothEqBands;
    QString m_configPath;
};

#endif
