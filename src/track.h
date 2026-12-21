#ifndef TRACK_H
#define TRACK_H

#include <QString>

struct Track {
    QString id;
    QString name;
    QString artist;
    QString album;
    qint64 durationMs = 0;

    bool isValid() const { return !id.isEmpty(); }
};

#endif
