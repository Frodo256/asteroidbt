/*
 * Copyright (C) 2026
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include <QGuiApplication>
#include <QQuickView>
#include <QScreen>
#include <QScopedPointer>
#include <QtQml>

#include <asteroidapp.h>

#include "bluetoothmanager.h"

int main(int argc, char *argv[])
{
    QScopedPointer<QGuiApplication> app(AsteroidApp::application(argc, argv));

    qmlRegisterType<BluetoothManager>("org.asteroid.btctl", 1, 0, "BluetoothManager");

    QScopedPointer<QQuickView> view(AsteroidApp::createView());

    view->setSource(QUrl("qrc:/qml/main.qml"));
    view->resize(app->primaryScreen()->size());
    view->show();

    return app->exec();
}
