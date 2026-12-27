/*
 * Copyright (C) 2026 - AsteroidOS Project
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include <QGuiApplication>
#include <QQuickItem>
#include <QQuickView>
#include <QScopedPointer>
#include <QtQml>

#include <asteroidapp.h>

#include "btmediacontrol.h"
#include "buttonwatchercontrol.h"
#include "librarybrowser.h"
#include "playermanager.h"
#include "systemvolume.h"

int main(int argc, char *argv[])
{
    QScopedPointer<QGuiApplication> app(AsteroidApp::application(argc, argv));

    qmlRegisterType<PlayerManager>("org.asteroid.player", 1, 0, "PlayerManager");
    qmlRegisterType<LibraryBrowser>("org.asteroid.player", 1, 0, "LibraryBrowser");

    SystemVolume systemVolume;

    QScopedPointer<QQuickView> view(AsteroidApp::createView());
    view->rootContext()->setContextProperty(QStringLiteral("volumeControl"), &systemVolume);
    view->setSource(QUrl(QStringLiteral("qrc:/qml/main.qml")));
    PlayerManager *player = view->rootObject()
                                ? view->rootObject()->findChild<PlayerManager *>(
                                      QStringLiteral("playerObj"))
                                : nullptr;
    BtMediaControl btMediaControl(player);
    ButtonWatcherControl buttonWatcherControl(player);
    view->resize(app->primaryScreen()->size());
    view->show();

    return app->exec();
}
