/*
 * Copyright (C) 2026
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#ifndef PAIRINGAGENT_H
#define PAIRINGAGENT_H

#include <QDBusObjectPath>
#include <QObject>

/*
 * Minimal BlueZ pairing agent.
 *
 * BlueZ calls these methods on the registered agent object while a device is
 * pairing.  With the NoInputNoOutput capability BlueZ normally uses "Just
 * Works" pairing and calls RequestConfirmation()/RequestAuthorization().  The
 * other methods are implemented so that devices which ask for a PIN or a
 * passkey do not leave the pairing operation hanging.
 */
class PairingAgent : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.bluez.Agent1")

public:
    explicit PairingAgent(QObject *parent = nullptr);

public Q_SLOTS:
    void Release();
    QString RequestPinCode(const QDBusObjectPath &device);
    void DisplayPinCode(const QDBusObjectPath &device, const QString &pincode);
    uint RequestPasskey(const QDBusObjectPath &device);
    void DisplayPasskey(const QDBusObjectPath &device, uint passkey, ushort entered);
    void RequestConfirmation(const QDBusObjectPath &device, uint passkey);
    void RequestAuthorization(const QDBusObjectPath &device);
    void AuthorizeService(const QDBusObjectPath &device, const QString &uuid);
    void Cancel();

signals:
    void released();
};

#endif // PAIRINGAGENT_H
