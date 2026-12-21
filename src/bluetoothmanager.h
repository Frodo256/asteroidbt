/*
 * Copyright (C) 2026
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#ifndef BLUETOOTHMANAGER_H
#define BLUETOOTHMANAGER_H

#include <QAbstractListModel>
#include <QDBusConnection>
#include <QDBusObjectPath>
#include <QHash>
#include <QList>
#include <QMap>
#include <QStringList>
#include <QVariantMap>

#include <functional>

class QDBusServiceWatcher;
class QTimer;
class PairingAgent;

/*
 * a{sa{sv}} as returned by org.freedesktop.DBus.ObjectManager.GetManagedObjects
 * and emitted by InterfacesAdded.  Registering this type with QtDBus lets the
 * ObjectManager signals be connected directly to our slots.
 */
typedef QMap<QString, QVariantMap> InterfaceList;
Q_DECLARE_METATYPE(InterfaceList)

/* a{oa{sa{sv}}}: object path -> interface list, as returned by
 * GetManagedObjects.  Not a D-Bus registered type: parseManagedObjects()
 * walks the argument manually because the outer key is an object path. */
typedef QMap<QString, InterfaceList> ManagedObjects;

/*
 * One watcher per BlueZ object path.  org.freedesktop.DBus.Properties sends
 * PropertiesChanged from the object path itself, but the signal arguments do
 * not include that path.  A tiny receiver per path keeps the mapping.
 */
class PropertiesWatcher : public QObject
{
    Q_OBJECT

public:
    explicit PropertiesWatcher(const QString &path, QObject *parent = nullptr);

signals:
    void propertiesChanged(const QString &path, const QVariantMap &changed,
                           const QStringList &invalidated);

public slots:
    void onPropertiesChanged(const QString &interface, const QVariantMap &changed,
                             const QStringList &invalidated);

private:
    QString m_path;
};

class BluetoothManager : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    Q_PROPERTY(bool powered READ powered NOTIFY poweredChanged)
    Q_PROPERTY(bool discovering READ discovering NOTIFY discoveringChanged)
    Q_PROPERTY(bool operationBusy READ operationBusy NOTIFY operationBusyChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(QString adapterPath READ adapterPath NOTIFY adapterPathChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorStringChanged)

public:
    enum Roles {
        AddressRole = Qt::UserRole + 1,
        NameRole,
        PairedRole,
        ConnectedRole,
        TrustedRole,
        RssiRole,
        IconRole,
        BusyRole,
        StatusRole,
        PathRole,
        AddressTypeRole,
        UuidsRole,
        BluezNameRole,
        AliasRole,
        BondedRole
    };

    explicit BluetoothManager(QObject *parent = nullptr);
    ~BluetoothManager() override;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool available() const { return m_available; }
    bool powered() const { return m_powered; }
    bool discovering() const { return m_discovering; }
    bool operationBusy() const { return m_operationBusy; }
    int count() const { return m_devices.size(); }
    QString adapterPath() const { return m_adapterPath; }
    QString errorString() const { return m_error; }

    Q_INVOKABLE void startDiscovery();
    Q_INVOKABLE void stopDiscovery();
    Q_INVOKABLE void toggleDevice(int row);
    Q_INVOKABLE void pairDevice(const QString &path);
    Q_INVOKABLE void forgetDevice(const QString &path);
    Q_INVOKABLE void clearError();
    Q_INVOKABLE void shutdown();

signals:
    void availableChanged();
    void poweredChanged();
    void discoveringChanged();
    void operationBusyChanged();
    void countChanged();
    void adapterPathChanged();
    void errorStringChanged();

private slots:
    void serviceRegistered(const QString &name);
    void serviceUnregistered(const QString &name);
    void onInterfacesAdded(const QDBusObjectPath &path, const InterfaceList &interfaces);
    void onInterfacesRemoved(const QDBusObjectPath &path, const QStringList &interfaces);
    void onPropertiesChanged(const QString &path, const QVariantMap &changed,
                             const QStringList &invalidated);
    void onDiscoveryTimeout();
    void onErrorTimeout();
    void onOperationTimeout();

private:
    struct DeviceEntry {
        QString path;
        QString address;
        QString addressType;
        QString alias;
        QString bluezName;
        QString displayName;
        QString icon;
        QString status;
        QStringList uuids;
        bool paired = false;
        bool connected = false;
        bool trusted = false;
        bool bonded = false;
        bool blocked = false;
        bool busy = false;
        int rssi = 0;
    };

    typedef std::function<void()> SuccessCallback;
    typedef std::function<void(const QString &)> ErrorCallback;

    void reload();
    void parseManagedObjects(const QVariant &value);
    void applyManagedObjects(const ManagedObjects &objects);
    DeviceEntry deviceFromProperties(const QString &path, const QVariantMap &properties) const;
    void setAdapterState(const QString &path, bool powered, bool discovering);
    void updateDisplayName(DeviceEntry &device) const;
    void updateStatus(DeviceEntry &device) const;
    QString iconForDevice(const QString &bluezIcon) const;

    int indexOfPath(const QString &path) const;
    int indexOfAddress(const QString &address) const;
    void upsertDevice(const DeviceEntry &device);
    void removeDevice(const QString &path);
    void clearDevices();

    void ensureWatcher(const QString &path);
    void removeWatcher(const QString &path);
    void clearWatchers();

    void callMethod(const QString &path, const QString &interface,
                    const QString &method, const QVariantList &arguments,
                    const SuccessCallback &onSuccess = SuccessCallback(),
                    const ErrorCallback &onError = ErrorCallback());
    void setDBusProperty(const QString &path, const QString &interface,
                         const QString &property, const QVariant &value,
                         const SuccessCallback &onSuccess = SuccessCallback(),
                         const ErrorCallback &onError = ErrorCallback());

    void setDeviceBusy(const QString &path, bool busy, const QString &status = QString());
    quint64 beginOperation(const QString &path);
    void endOperation(quint64 serial);
    bool isOperationCurrent(quint64 serial) const;
    void finishOperation(quint64 serial, const QString &path, const QString &error);

    void connectDevice(const QString &path);
    void disconnectDevice(const QString &path);
    void trustAndConnect(quint64 serial, const QString &path);
    void trustDevice(const QString &path, const SuccessCallback &onDone);

    void ensureAgent(const std::function<void(bool)> &callback);
    void releaseAgent();

    void setError(const QString &message);
    QString friendlyError(const QString &error) const;

    QDBusConnection m_bus;
    QDBusServiceWatcher *m_serviceWatcher = nullptr;
    PairingAgent *m_agent = nullptr;
    QHash<QString, PropertiesWatcher *> m_watchers;

    QList<DeviceEntry> m_devices;
    QString m_adapterPath;
    QString m_error;
    QString m_operationPath;

    bool m_available = false;
    bool m_powered = false;
    bool m_discovering = false;
    bool m_operationBusy = false;
    bool m_agentRegistered = false;
    bool m_agentExported = false;
    bool m_omConnected = false;
    quint64 m_operationSerial = 0;

    QTimer *m_errorTimer = nullptr;
    QTimer *m_discoveryTimer = nullptr;
    QTimer *m_operationTimer = nullptr;
};

#endif // BLUETOOTHMANAGER_H
