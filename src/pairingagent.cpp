/*
 * Copyright (C) 2026
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include "pairingagent.h"

#include <QDebug>

PairingAgent::PairingAgent(QObject *parent)
    : QObject(parent)
{
}

void PairingAgent::Release()
{
    qDebug() << "BlueZ released the pairing agent";
    emit released();
}

QString PairingAgent::RequestPinCode(const QDBusObjectPath &device)
{
    qDebug() << "Pairing agent: PIN requested by" << device.path();
    return QStringLiteral("0000");
}

void PairingAgent::DisplayPinCode(const QDBusObjectPath &device, const QString &pincode)
{
    qDebug() << "Pairing agent: PIN for" << device.path() << "is" << pincode;
}

uint PairingAgent::RequestPasskey(const QDBusObjectPath &device)
{
    qDebug() << "Pairing agent: passkey requested by" << device.path();
    return 0;
}

void PairingAgent::DisplayPasskey(const QDBusObjectPath &device, uint passkey, ushort entered)
{
    qDebug() << "Pairing agent: passkey for" << device.path()
             << "is" << passkey << "entered" << entered;
}

void PairingAgent::RequestConfirmation(const QDBusObjectPath &device, uint passkey)
{
    qDebug() << "Pairing agent: accepting passkey" << passkey
             << "for" << device.path();
}

void PairingAgent::RequestAuthorization(const QDBusObjectPath &device)
{
    qDebug() << "Pairing agent: authorizing" << device.path();
}

void PairingAgent::AuthorizeService(const QDBusObjectPath &device, const QString &uuid)
{
    qDebug() << "Pairing agent: authorizing service" << uuid
             << "on" << device.path();
}

void PairingAgent::Cancel()
{
    qDebug() << "Pairing agent: pairing cancelled";
}
