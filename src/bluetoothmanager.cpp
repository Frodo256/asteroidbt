/*
 * Copyright (C) 2026
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include "bluetoothmanager.h"
#include "pairingagent.h"

#include <QDBusArgument>
#include <QDBusConnectionInterface>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QDebug>
#include <QTimer>
#include <QVector>

#include <algorithm>

namespace {
const char kBlueZService[] = "org.bluez";
const char kObjectManagerPath[] = "/";
const char kObjectManagerInterface[] = "org.freedesktop.DBus.ObjectManager";
const char kPropertiesInterface[] = "org.freedesktop.DBus.Properties";
const char kAdapterInterface[] = "org.bluez.Adapter1";
const char kDeviceInterface[] = "org.bluez.Device1";
const char kAgentManagerPath[] = "/org/bluez";
const char kAgentManagerInterface[] = "org.bluez.AgentManager1";
const char kAgentPath[] = "/org/asteroid/btctl/agent";

const int kDiscoverySeconds = 45;
const int kOperationSeconds = 60;
const int kErrorSeconds = 7;

bool isAlreadyConnectedError(const QString &error)
{
    return error.contains(QStringLiteral("AlreadyConnected"), Qt::CaseInsensitive);
}

bool isNotConnectedError(const QString &error)
{
    return error.contains(QStringLiteral("NotConnected"), Qt::CaseInsensitive);
}
}

PropertiesWatcher::PropertiesWatcher(const QString &path, QObject *parent)
    : QObject(parent), m_path(path)
{
}

void PropertiesWatcher::onPropertiesChanged(const QString &interface,
                                            const QVariantMap &changed,
                                            const QStringList &invalidated)
{
    Q_UNUSED(interface);
    emit propertiesChanged(m_path, changed, invalidated);
}

BluetoothManager::BluetoothManager(QObject *parent)
    : QAbstractListModel(parent),
      m_bus(QDBusConnection::systemBus())
{
    qDBusRegisterMetaType<InterfaceList>();

    m_errorTimer = new QTimer(this);
    m_errorTimer->setSingleShot(true);
    connect(m_errorTimer, &QTimer::timeout, this, &BluetoothManager::onErrorTimeout);

    m_discoveryTimer = new QTimer(this);
    m_discoveryTimer->setSingleShot(true);
    connect(m_discoveryTimer, &QTimer::timeout, this, &BluetoothManager::onDiscoveryTimeout);

    m_operationTimer = new QTimer(this);
    m_operationTimer->setSingleShot(true);
    connect(m_operationTimer, &QTimer::timeout, this, &BluetoothManager::onOperationTimeout);

    m_agent = new PairingAgent(this);
    connect(m_agent, &PairingAgent::released, this, [this]() {
        /* BlueZ releases the agent when another agent takes over or when the
         * adapter goes away.  Re-register lazily on the next pairing. */
        m_agentRegistered = false;
    });
    m_agentExported = m_bus.registerObject(QString::fromLatin1(kAgentPath), m_agent,
                                           QDBusConnection::ExportAllSlots);

    m_serviceWatcher = new QDBusServiceWatcher(
        QString::fromLatin1(kBlueZService), m_bus,
        QDBusServiceWatcher::WatchForRegistration | QDBusServiceWatcher::WatchForUnregistration,
        this);
    connect(m_serviceWatcher, &QDBusServiceWatcher::serviceRegistered,
            this, &BluetoothManager::serviceRegistered);
    connect(m_serviceWatcher, &QDBusServiceWatcher::serviceUnregistered,
            this, &BluetoothManager::serviceUnregistered);

    if (m_bus.isConnected()) {
        const QDBusReply<bool> reply =
            m_bus.interface()->isServiceRegistered(QString::fromLatin1(kBlueZService));
        if (reply.isValid() && reply.value())
            serviceRegistered(QString::fromLatin1(kBlueZService));
        else
            serviceUnregistered(QString::fromLatin1(kBlueZService));
    } else {
        qWarning() << "Cannot connect to the system D-Bus";
    }
}

BluetoothManager::~BluetoothManager()
{
    shutdown();
    if (m_agentExported)
        m_bus.unregisterObject(QString::fromLatin1(kAgentPath));
}

int BluetoothManager::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;
    return m_devices.size();
}

QVariant BluetoothManager::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_devices.size())
        return QVariant();

    const DeviceEntry &device = m_devices.at(index.row());
    switch (role) {
    case AddressRole:
        return device.address;
    case NameRole:
        return device.displayName;
    case PairedRole:
        return device.paired;
    case ConnectedRole:
        return device.connected;
    case TrustedRole:
        return device.trusted;
    case RssiRole:
        return device.rssi;
    case IconRole:
        return device.icon;
    case BusyRole:
        return device.busy;
    case StatusRole:
        return device.status;
    case PathRole:
        return device.path;
    case AddressTypeRole:
        return device.addressType;
    case UuidsRole:
        return device.uuids;
    case BluezNameRole:
        return device.bluezName;
    case AliasRole:
        return device.alias;
    case BondedRole:
        return device.bonded;
    default:
        return QVariant();
    }
}

QHash<int, QByteArray> BluetoothManager::roleNames() const
{
    QHash<int, QByteArray> roles;
    roles.insert(AddressRole, "address");
    roles.insert(NameRole, "name");
    roles.insert(PairedRole, "paired");
    roles.insert(ConnectedRole, "connected");
    roles.insert(TrustedRole, "trusted");
    roles.insert(RssiRole, "rssi");
    roles.insert(IconRole, "icon");
    roles.insert(BusyRole, "busy");
    roles.insert(StatusRole, "status");
    roles.insert(PathRole, "path");
    roles.insert(AddressTypeRole, "addressType");
    roles.insert(UuidsRole, "uuids");
    roles.insert(BluezNameRole, "bluezName");
    roles.insert(AliasRole, "alias");
    roles.insert(BondedRole, "bonded");
    return roles;
}

void BluetoothManager::serviceRegistered(const QString &name)
{
    Q_UNUSED(name);

    m_bus.disconnect(QString::fromLatin1(kBlueZService),
                     QString::fromLatin1(kObjectManagerPath),
                     QString::fromLatin1(kObjectManagerInterface),
                     QStringLiteral("InterfacesAdded"),
                     this,
                     SLOT(onInterfacesAdded(QDBusObjectPath,InterfaceList)));
    m_bus.disconnect(QString::fromLatin1(kBlueZService),
                     QString::fromLatin1(kObjectManagerPath),
                     QString::fromLatin1(kObjectManagerInterface),
                     QStringLiteral("InterfacesRemoved"),
                     this,
                     SLOT(onInterfacesRemoved(QDBusObjectPath,QStringList)));

    m_bus.connect(QString::fromLatin1(kBlueZService),
                  QString::fromLatin1(kObjectManagerPath),
                  QString::fromLatin1(kObjectManagerInterface),
                  QStringLiteral("InterfacesAdded"),
                  QStringLiteral("oa{sa{sv}}"),
                  this,
                  SLOT(onInterfacesAdded(QDBusObjectPath,InterfaceList)));
    m_bus.connect(QString::fromLatin1(kBlueZService),
                  QString::fromLatin1(kObjectManagerPath),
                  QString::fromLatin1(kObjectManagerInterface),
                  QStringLiteral("InterfacesRemoved"),
                  QStringLiteral("oas"),
                  this,
                  SLOT(onInterfacesRemoved(QDBusObjectPath,QStringList)));
    m_omConnected = true;

    if (!m_available) {
        m_available = true;
        emit availableChanged();
    }

    m_agentRegistered = false;
    reload();
}

void BluetoothManager::serviceUnregistered(const QString &name)
{
    Q_UNUSED(name);

    if (m_omConnected) {
        m_bus.disconnect(QString::fromLatin1(kBlueZService),
                         QString::fromLatin1(kObjectManagerPath),
                         QString::fromLatin1(kObjectManagerInterface),
                         QStringLiteral("InterfacesAdded"),
                         this,
                         SLOT(onInterfacesAdded(QDBusObjectPath,InterfaceList)));
        m_bus.disconnect(QString::fromLatin1(kBlueZService),
                         QString::fromLatin1(kObjectManagerPath),
                         QString::fromLatin1(kObjectManagerInterface),
                         QStringLiteral("InterfacesRemoved"),
                         this,
                         SLOT(onInterfacesRemoved(QDBusObjectPath,QStringList)));
        m_omConnected = false;
    }

    m_agentRegistered = false;
    m_discoveryTimer->stop();
    m_operationTimer->stop();
    m_operationPath.clear();
    if (m_operationBusy) {
        m_operationBusy = false;
        emit operationBusyChanged();
    }

    if (m_available) {
        m_available = false;
        emit availableChanged();
    }
    if (!m_adapterPath.isEmpty()) {
        m_adapterPath.clear();
        emit adapterPathChanged();
    }
    if (m_powered) {
        m_powered = false;
        emit poweredChanged();
    }
    if (m_discovering) {
        m_discovering = false;
        emit discoveringChanged();
    }

    clearDevices();
    clearWatchers();
}

void BluetoothManager::reload()
{
    const QDBusMessage message = QDBusMessage::createMethodCall(
        QString::fromLatin1(kBlueZService),
        QString::fromLatin1(kObjectManagerPath),
        QString::fromLatin1(kObjectManagerInterface),
        QStringLiteral("GetManagedObjects"));

    QDBusPendingCall call = m_bus.asyncCall(message);
    QDBusPendingCallWatcher *watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this](QDBusPendingCallWatcher *finishedWatcher) {
        const QDBusPendingReply<> reply = *finishedWatcher;
        if (reply.isError()) {
            setError(friendlyError(reply.error().name() + QStringLiteral(": ") +
                                   reply.error().message()));
        } else {
            const QDBusMessage replyMessage = finishedWatcher->reply();
            if (!replyMessage.arguments().isEmpty())
                parseManagedObjects(replyMessage.arguments().first());
        }
        finishedWatcher->deleteLater();
    });
}

void BluetoothManager::parseManagedObjects(const QVariant &value)
{
    const QDBusArgument argument = value.value<QDBusArgument>();
    if (argument.currentType() != QDBusArgument::MapType)
        return;

    /*
     * GetManagedObjects returns a{oa{sa{sv}}}: the keys are object paths,
     * which is why this cannot be demarshalled straight into InterfaceList
     * (that map is keyed by interface name).  Collect into a path-keyed map
     * and hand the model update to applyManagedObjects().
     */
    ManagedObjects objects;

    argument.beginMap();
    while (!argument.atEnd()) {
        QDBusObjectPath objectPath;
        InterfaceList interfaces;

        argument.beginMapEntry();
        argument >> objectPath >> interfaces;
        argument.endMapEntry();

        objects.insert(objectPath.path(), interfaces);
    }
    argument.endMap();

    applyManagedObjects(objects);
}

void BluetoothManager::applyManagedObjects(const ManagedObjects &objects)
{
    QString adapterPath;
    bool adapterPowered = false;
    bool adapterDiscovering = false;
    QList<DeviceEntry> devices;

    for (auto it = objects.constBegin(); it != objects.constEnd(); ++it) {
        const QString &path = it.key();
        const InterfaceList &interfaces = it.value();

        if (interfaces.contains(QString::fromLatin1(kAdapterInterface))) {
            const QVariantMap properties =
                interfaces.value(QString::fromLatin1(kAdapterInterface));
            if (adapterPath.isEmpty()) {
                adapterPath = path;
                adapterPowered = properties.value(QStringLiteral("Powered")).toBool();
                adapterDiscovering =
                    properties.value(QStringLiteral("Discovering")).toBool();
            }
            ensureWatcher(path);
        } else if (interfaces.contains(QString::fromLatin1(kDeviceInterface))) {
            const DeviceEntry device = deviceFromProperties(
                path,
                interfaces.value(QString::fromLatin1(kDeviceInterface)));
            if (!device.blocked)
                devices.append(device);
            ensureWatcher(path);
        }
    }

    for (DeviceEntry &device : devices) {
        const int oldIndex = indexOfPath(device.path);
        if (oldIndex >= 0) {
            const DeviceEntry &oldDevice = m_devices.at(oldIndex);
            if (oldDevice.busy) {
                device.busy = true;
                device.status = oldDevice.status;
            }
        }
    }

    std::sort(devices.begin(), devices.end(),
              [](const DeviceEntry &a, const DeviceEntry &b) {
        if (a.connected != b.connected)
            return a.connected;
        if (a.paired != b.paired)
            return a.paired;

        /* RSSI is 0 when BlueZ has no reading (for example a paired device
         * that is not currently in range).  Those belong at the bottom. */
        const bool aHasRssi = a.rssi < 0;
        const bool bHasRssi = b.rssi < 0;
        if (aHasRssi != bHasRssi)
            return aHasRssi;
        if (a.rssi != b.rssi)
            return a.rssi > b.rssi;
        return a.displayName.compare(b.displayName, Qt::CaseInsensitive) < 0;
    });

    setAdapterState(adapterPath, adapterPowered, adapterDiscovering);

    beginResetModel();
    m_devices = devices;
    endResetModel();
    emit countChanged();
}

BluetoothManager::DeviceEntry BluetoothManager::deviceFromProperties(
    const QString &path, const QVariantMap &properties) const
{
    DeviceEntry device;
    device.path = path;
    device.address = properties.value(QStringLiteral("Address")).toString();
    device.addressType = properties.value(QStringLiteral("AddressType")).toString();
    device.alias = properties.value(QStringLiteral("Alias")).toString();
    device.bluezName = properties.value(QStringLiteral("Name")).toString();
    device.paired = properties.value(QStringLiteral("Paired")).toBool();
    device.connected = properties.value(QStringLiteral("Connected")).toBool();
    device.trusted = properties.value(QStringLiteral("Trusted")).toBool();
    device.bonded = properties.value(QStringLiteral("Bonded")).toBool();
    device.blocked = properties.value(QStringLiteral("Blocked")).toBool();
    device.rssi = properties.value(QStringLiteral("RSSI")).toInt();
    device.icon = iconForDevice(properties.value(QStringLiteral("Icon")).toString());

    const QVariant uuidsValue = properties.value(QStringLiteral("UUIDs"));
    if (uuidsValue.canConvert<QStringList>())
        device.uuids = uuidsValue.toStringList();
    else if (uuidsValue.canConvert<QVariantList>()) {
        const QVariantList list = uuidsValue.toList();
        for (const QVariant &item : list)
            device.uuids.append(item.toString());
    }

    updateDisplayName(device);
    updateStatus(device);
    return device;
}

void BluetoothManager::setAdapterState(const QString &path, bool powered, bool discovering)
{
    if (!powered)
        discovering = false;

    if (m_adapterPath != path) {
        m_adapterPath = path;
        emit adapterPathChanged();
    }
    if (m_powered != powered) {
        m_powered = powered;
        emit poweredChanged();
    }
    if (m_discovering != discovering) {
        m_discovering = discovering;
        emit discoveringChanged();
    }

    if (powered && discovering) {
        if (!m_discoveryTimer->isActive())
            m_discoveryTimer->start(kDiscoverySeconds * 1000);
    } else {
        m_discoveryTimer->stop();
    }
}

void BluetoothManager::updateDisplayName(DeviceEntry &device) const
{
    if (!device.alias.isEmpty() && device.alias != device.address)
        device.displayName = device.alias;
    else if (!device.bluezName.isEmpty() && device.bluezName != device.address)
        device.displayName = device.bluezName;
    else
        device.displayName = device.address;

    if (device.displayName.isEmpty())
        device.displayName = tr("Unknown device");
}

void BluetoothManager::updateStatus(DeviceEntry &device) const
{
    if (device.busy)
        return;

    if (device.connected)
        device.status = tr("Connected");
    else if (device.paired)
        device.status = tr("Paired - tap to connect");
    else
        device.status = tr("Tap to pair");
}

QString BluetoothManager::iconForDevice(const QString &bluezIcon) const
{
    const QString icon = bluezIcon.toLower();
    if (icon.contains(QStringLiteral("headset")) ||
        icon.contains(QStringLiteral("headphone")) ||
        icon.contains(QStringLiteral("audio")))
        return QStringLiteral("ios-headset-outline");
    if (icon.contains(QStringLiteral("keyboard")))
        return QStringLiteral("ios-keypad-outline");
    if (icon.contains(QStringLiteral("mouse")))
        return QStringLiteral("ios-keypad-outline");
    if (icon.contains(QStringLiteral("game")) ||
        icon.contains(QStringLiteral("joystick")))
        return QStringLiteral("ios-game-controller-a-outline");
    if (icon.contains(QStringLiteral("phone")))
        return QStringLiteral("ios-phone-portrait");
    if (icon.contains(QStringLiteral("computer")) ||
        icon.contains(QStringLiteral("laptop")))
        return QStringLiteral("ios-laptop");
    if (icon.contains(QStringLiteral("watch")))
        return QStringLiteral("ios-watch");
    return QStringLiteral("ios-bluetooth-outline");
}

int BluetoothManager::indexOfPath(const QString &path) const
{
    for (int i = 0; i < m_devices.size(); ++i) {
        if (m_devices.at(i).path == path)
            return i;
    }
    return -1;
}

int BluetoothManager::indexOfAddress(const QString &address) const
{
    if (address.isEmpty())
        return -1;
    for (int i = 0; i < m_devices.size(); ++i) {
        if (m_devices.at(i).address == address)
            return i;
    }
    return -1;
}

void BluetoothManager::upsertDevice(const DeviceEntry &device)
{
    int index = indexOfPath(device.path);
    if (index < 0)
        index = indexOfAddress(device.address);

    if (index >= 0) {
        DeviceEntry &existing = m_devices[index];
        const bool wasBusy = existing.busy;
        const QString oldStatus = existing.status;
        const QString oldPath = existing.path;

        existing = device;
        if (wasBusy) {
            existing.busy = true;
            existing.status = oldStatus;
        } else {
            updateStatus(existing);
        }

        if (oldPath != existing.path) {
            removeWatcher(oldPath);
            ensureWatcher(existing.path);
        }

        const QModelIndex modelIndex = this->index(index);
        emit dataChanged(modelIndex, modelIndex,
                         QVector<int>() << AddressRole << NameRole << PairedRole
                                        << ConnectedRole << TrustedRole << RssiRole
                                        << IconRole << BusyRole << StatusRole
                                        << PathRole << AddressTypeRole << UuidsRole
                                        << BluezNameRole << AliasRole << BondedRole);
    } else {
        beginInsertRows(QModelIndex(), m_devices.size(), m_devices.size());
        m_devices.append(device);
        endInsertRows();
        emit countChanged();
        ensureWatcher(device.path);
    }
}

void BluetoothManager::removeDevice(const QString &path)
{
    const int index = indexOfPath(path);
    if (index < 0)
        return;

    beginRemoveRows(QModelIndex(), index, index);
    m_devices.removeAt(index);
    endRemoveRows();
    emit countChanged();
    removeWatcher(path);

    if (m_operationBusy && m_operationPath == path) {
        const quint64 serial = m_operationSerial;
        endOperation(serial);
        releaseAgent();
    }
}

void BluetoothManager::clearDevices()
{
    if (m_devices.isEmpty())
        return;

    beginResetModel();
    m_devices.clear();
    endResetModel();
    emit countChanged();
}

void BluetoothManager::ensureWatcher(const QString &path)
{
    if (path.isEmpty() || m_watchers.contains(path))
        return;

    PropertiesWatcher *watcher = new PropertiesWatcher(path, this);
    const bool connected =
        m_bus.connect(QString::fromLatin1(kBlueZService), path,
                      QString::fromLatin1(kPropertiesInterface),
                      QStringLiteral("PropertiesChanged"),
                      QStringLiteral("sa{sv}as"),
                      watcher,
                      SLOT(onPropertiesChanged(QString,QVariantMap,QStringList)));
    if (!connected) {
        watcher->deleteLater();
        return;
    }

    connect(watcher, &PropertiesWatcher::propertiesChanged,
            this, &BluetoothManager::onPropertiesChanged);
    m_watchers.insert(path, watcher);
}

void BluetoothManager::removeWatcher(const QString &path)
{
    PropertiesWatcher *watcher = m_watchers.take(path);
    if (!watcher)
        return;

    m_bus.disconnect(QString::fromLatin1(kBlueZService), path,
                     QString::fromLatin1(kPropertiesInterface),
                     QStringLiteral("PropertiesChanged"),
                     watcher,
                     SLOT(onPropertiesChanged(QString,QVariantMap,QStringList)));
    watcher->deleteLater();
}

void BluetoothManager::clearWatchers()
{
    for (auto it = m_watchers.begin(); it != m_watchers.end(); ++it) {
        m_bus.disconnect(QString::fromLatin1(kBlueZService), it.key(),
                         QString::fromLatin1(kPropertiesInterface),
                         QStringLiteral("PropertiesChanged"),
                         it.value(),
                         SLOT(onPropertiesChanged(QString,QVariantMap,QStringList)));
        it.value()->deleteLater();
    }
    m_watchers.clear();
}

void BluetoothManager::onInterfacesAdded(const QDBusObjectPath &path,
                                         const InterfaceList &interfaces)
{
    const bool hadAdapter = !m_adapterPath.isEmpty();

    if (interfaces.contains(QString::fromLatin1(kAdapterInterface))) {
        const QVariantMap properties =
            interfaces.value(QString::fromLatin1(kAdapterInterface));
        setAdapterState(path.path(),
                        properties.value(QStringLiteral("Powered")).toBool(),
                        properties.value(QStringLiteral("Discovering")).toBool());
        ensureWatcher(path.path());

        if (!hadAdapter)
            reload();
    }

    if (interfaces.contains(QString::fromLatin1(kDeviceInterface))) {
        const DeviceEntry device = deviceFromProperties(
            path.path(), interfaces.value(QString::fromLatin1(kDeviceInterface)));
        if (device.blocked)
            removeDevice(path.path());
        else
            upsertDevice(device);
        ensureWatcher(path.path());
    }
}

void BluetoothManager::onInterfacesRemoved(const QDBusObjectPath &path,
                                           const QStringList &interfaces)
{
    if (path.path() == m_adapterPath) {
        setAdapterState(QString(), false, false);
        clearDevices();
        clearWatchers();
        return;
    }

    if (interfaces.contains(QString::fromLatin1(kDeviceInterface)) ||
        interfaces.contains(QString::fromLatin1(kAdapterInterface))) {
        removeDevice(path.path());
        removeWatcher(path.path());
    }
}

void BluetoothManager::onPropertiesChanged(const QString &path,
                                           const QVariantMap &changed,
                                           const QStringList &invalidated)
{
    if (path == m_adapterPath) {
        if (invalidated.contains(QStringLiteral("Powered")) ||
            invalidated.contains(QStringLiteral("Discovering"))) {
            /* Adapter state is changing (e.g. being powered off from Settings).
             * Avoid reloading or issuing discovery calls during the transition;
             * BlueZ will report the final state via Interfaces/Properties signals. */
            if (!m_powered)
                m_discoveryTimer->stop();
            return;
        }

        bool powered = m_powered;
        bool discovering = m_discovering;
        if (changed.contains(QStringLiteral("Powered")))
            powered = changed.value(QStringLiteral("Powered")).toBool();
        if (changed.contains(QStringLiteral("Discovering")))
            discovering = changed.value(QStringLiteral("Discovering")).toBool();

        if (changed.contains(QStringLiteral("Powered")) ||
            changed.contains(QStringLiteral("Discovering"))) {
            if (!powered) {
                m_discoveryTimer->stop();
                setAdapterState(path, false, false);
            } else {
                setAdapterState(path, powered, discovering);
            }
        }
        return;
    }

    const int index = indexOfPath(path);
    if (index < 0)
        return;

    DeviceEntry &device = m_devices[index];

    if (changed.contains(QStringLiteral("Blocked")) &&
        changed.value(QStringLiteral("Blocked")).toBool()) {
        removeDevice(path);
        return;
    }

    if (changed.contains(QStringLiteral("Address")))
        device.address = changed.value(QStringLiteral("Address")).toString();
    if (changed.contains(QStringLiteral("AddressType")))
        device.addressType = changed.value(QStringLiteral("AddressType")).toString();
    if (changed.contains(QStringLiteral("Alias")))
        device.alias = changed.value(QStringLiteral("Alias")).toString();
    if (changed.contains(QStringLiteral("Name")))
        device.bluezName = changed.value(QStringLiteral("Name")).toString();
    if (changed.contains(QStringLiteral("Paired")))
        device.paired = changed.value(QStringLiteral("Paired")).toBool();
    if (changed.contains(QStringLiteral("Connected")))
        device.connected = changed.value(QStringLiteral("Connected")).toBool();
    if (changed.contains(QStringLiteral("Trusted")))
        device.trusted = changed.value(QStringLiteral("Trusted")).toBool();
    if (changed.contains(QStringLiteral("Bonded")))
        device.bonded = changed.value(QStringLiteral("Bonded")).toBool();
    if (changed.contains(QStringLiteral("RSSI")))
        device.rssi = changed.value(QStringLiteral("RSSI")).toInt();
    if (changed.contains(QStringLiteral("Icon")))
        device.icon = iconForDevice(changed.value(QStringLiteral("Icon")).toString());
    if (changed.contains(QStringLiteral("UUIDs"))) {
        const QVariant uuidsValue = changed.value(QStringLiteral("UUIDs"));
        device.uuids.clear();
        if (uuidsValue.canConvert<QStringList>())
            device.uuids = uuidsValue.toStringList();
        else if (uuidsValue.canConvert<QVariantList>()) {
            const QVariantList list = uuidsValue.toList();
            for (const QVariant &item : list)
                device.uuids.append(item.toString());
        }
    }

    if (changed.contains(QStringLiteral("Address")) ||
        changed.contains(QStringLiteral("Alias")) ||
        changed.contains(QStringLiteral("Name")))
        updateDisplayName(device);

    if (!device.busy)
        updateStatus(device);

    const QModelIndex modelIndex = this->index(index);
    emit dataChanged(modelIndex, modelIndex,
                     QVector<int>() << AddressRole << NameRole << PairedRole
                                    << ConnectedRole << TrustedRole << RssiRole
                                    << IconRole << BusyRole << StatusRole
                                    << AddressTypeRole << UuidsRole
                                    << BluezNameRole << AliasRole << BondedRole);
}

void BluetoothManager::onDiscoveryTimeout()
{
    stopDiscovery();
}

void BluetoothManager::onErrorTimeout()
{
    if (m_error.isEmpty())
        return;
    m_error.clear();
    emit errorStringChanged();
}

void BluetoothManager::onOperationTimeout()
{
    if (!m_operationBusy)
        return;

    const quint64 serial = m_operationSerial;
    const QString path = m_operationPath;

    setDeviceBusy(path, false);
    endOperation(serial);
    releaseAgent();
    setError(tr("Bluetooth operation timed out"));
}

void BluetoothManager::startDiscovery()
{
    if (m_adapterPath.isEmpty()) {
        setError(tr("Bluetooth adapter not found"));
        return;
    }
    if (!m_powered) {
        setError(tr("Turn Bluetooth on first"));
        return;
    }
    if (m_discovering) {
        m_discoveryTimer->start(kDiscoverySeconds * 1000);
        return;
    }

    const QString adapter = m_adapterPath;
    callMethod(adapter, QString::fromLatin1(kAdapterInterface),
               QStringLiteral("StartDiscovery"), QVariantList(),
               [this, adapter]() {
        if (adapter != m_adapterPath)
            return;
        setAdapterState(adapter, true, true);
        m_discoveryTimer->start(kDiscoverySeconds * 1000);
    },
               [this, adapter](const QString &error) {
        if (adapter != m_adapterPath)
            return;
        if (error.contains(QStringLiteral("InProgress")) ||
            error.contains(QStringLiteral("Already"))) {
            setAdapterState(adapter, true, true);
            m_discoveryTimer->start(kDiscoverySeconds * 1000);
        } else {
            setError(friendlyError(error));
        }
    });
}

void BluetoothManager::stopDiscovery()
{
    m_discoveryTimer->stop();

    if (m_adapterPath.isEmpty())
        return;

    const QString adapter = m_adapterPath;
    setAdapterState(adapter, m_powered, false);

    callMethod(adapter, QString::fromLatin1(kAdapterInterface),
               QStringLiteral("StopDiscovery"), QVariantList(),
               [this, adapter]() {
        if (adapter == m_adapterPath)
            setAdapterState(adapter, m_powered, false);
    },
               [this, adapter](const QString &error) {
        if (adapter != m_adapterPath)
            return;
        setAdapterState(adapter, m_powered, false);
        if (!error.contains(QStringLiteral("NotReady")) &&
            !error.contains(QStringLiteral("Failed")))
            setError(friendlyError(error));
    });
}

void BluetoothManager::toggleDevice(int row)
{
    if (m_operationBusy)
        return;
    if (row < 0 || row >= m_devices.size())
        return;

    const DeviceEntry device = m_devices.at(row);
    if (device.busy)
        return;

    if (device.connected)
        disconnectDevice(device.path);
    else if (device.paired)
        connectDevice(device.path);
    else
        pairDevice(device.path);
}

void BluetoothManager::clearError()
{
    m_errorTimer->stop();
    if (m_error.isEmpty())
        return;
    m_error.clear();
    emit errorStringChanged();
}

void BluetoothManager::shutdown()
{
    m_discoveryTimer->stop();
    m_operationTimer->stop();

    if (m_discovering && !m_adapterPath.isEmpty()) {
        QDBusMessage message = QDBusMessage::createMethodCall(
            QString::fromLatin1(kBlueZService), m_adapterPath,
            QString::fromLatin1(kAdapterInterface),
            QStringLiteral("StopDiscovery"));
        m_bus.call(message, QDBus::Block, 500);
        m_discovering = false;
    }

    if (m_agentRegistered) {
        QVariantList arguments;
        arguments << QVariant::fromValue(
            QDBusObjectPath(QString::fromLatin1(kAgentPath)));
        QDBusMessage message = QDBusMessage::createMethodCall(
            QString::fromLatin1(kBlueZService),
            QString::fromLatin1(kAgentManagerPath),
            QString::fromLatin1(kAgentManagerInterface),
            QStringLiteral("UnregisterAgent"));
        message.setArguments(arguments);
        m_bus.call(message, QDBus::Block, 500);
        m_agentRegistered = false;
    }
}

void BluetoothManager::callMethod(const QString &path, const QString &interface,
                                  const QString &method,
                                  const QVariantList &arguments,
                                  const SuccessCallback &onSuccess,
                                  const ErrorCallback &onError)
{
    QDBusMessage message = QDBusMessage::createMethodCall(
        QString::fromLatin1(kBlueZService), path, interface, method);
    if (!arguments.isEmpty())
        message.setArguments(arguments);

    const QDBusPendingCall call = m_bus.asyncCall(message);
    QDBusPendingCallWatcher *watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [onSuccess, onError](QDBusPendingCallWatcher *finishedWatcher) {
        const QDBusPendingReply<> reply = *finishedWatcher;
        if (reply.isError()) {
            if (onError)
                onError(reply.error().name() + QStringLiteral(": ") +
                        reply.error().message());
        } else if (onSuccess) {
            onSuccess();
        }
        finishedWatcher->deleteLater();
    });
}

void BluetoothManager::setDBusProperty(const QString &path, const QString &interface,
                                       const QString &property, const QVariant &value,
                                       const SuccessCallback &onSuccess,
                                       const ErrorCallback &onError)
{
    QVariantList arguments;
    arguments << interface << property << QVariant::fromValue(QDBusVariant(value));
    callMethod(path, QString::fromLatin1(kPropertiesInterface),
               QStringLiteral("Set"), arguments, onSuccess, onError);
}

void BluetoothManager::setDeviceBusy(const QString &path, bool busy,
                                     const QString &status)
{
    const int index = indexOfPath(path);
    if (index < 0)
        return;

    DeviceEntry &device = m_devices[index];
    device.busy = busy;
    if (!status.isEmpty())
        device.status = status;
    else
        updateStatus(device);

    const QModelIndex modelIndex = this->index(index);
    emit dataChanged(modelIndex, modelIndex,
                     QVector<int>() << BusyRole << StatusRole);
}

quint64 BluetoothManager::beginOperation(const QString &path)
{
    ++m_operationSerial;
    m_operationPath = path;

    if (!m_operationBusy) {
        m_operationBusy = true;
        emit operationBusyChanged();
    }
    m_operationTimer->start(kOperationSeconds * 1000);
    return m_operationSerial;
}

void BluetoothManager::endOperation(quint64 serial)
{
    if (serial != m_operationSerial)
        return;

    m_operationTimer->stop();
    m_operationPath.clear();

    if (m_operationBusy) {
        m_operationBusy = false;
        emit operationBusyChanged();
    }
}

bool BluetoothManager::isOperationCurrent(quint64 serial) const
{
    return m_operationBusy && serial == m_operationSerial;
}

void BluetoothManager::finishOperation(quint64 serial, const QString &path,
                                       const QString &error)
{
    if (!isOperationCurrent(serial))
        return;

    setDeviceBusy(path, false);
    endOperation(serial);
    releaseAgent();

    if (!error.isEmpty())
        setError(error);
}

void BluetoothManager::connectDevice(const QString &path)
{
    const quint64 serial = beginOperation(path);
    setDeviceBusy(path, true, tr("Connecting..."));

    callMethod(path, QString::fromLatin1(kDeviceInterface),
               QStringLiteral("Connect"), QVariantList(),
               [this, serial, path]() {
        if (!isOperationCurrent(serial))
            return;
        finishOperation(serial, path, QString());
    },
               [this, serial, path](const QString &error) {
        if (!isOperationCurrent(serial))
            return;
        if (isAlreadyConnectedError(error))
            finishOperation(serial, path, QString());
        else
            finishOperation(serial, path, friendlyError(error));
    });
}

void BluetoothManager::disconnectDevice(const QString &path)
{
    const quint64 serial = beginOperation(path);
    setDeviceBusy(path, true, tr("Disconnecting..."));

    callMethod(path, QString::fromLatin1(kDeviceInterface),
               QStringLiteral("Disconnect"), QVariantList(),
               [this, serial, path]() {
        if (!isOperationCurrent(serial))
            return;
        finishOperation(serial, path, QString());
    },
               [this, serial, path](const QString &error) {
        if (!isOperationCurrent(serial))
            return;
        if (isNotConnectedError(error))
            finishOperation(serial, path, QString());
        else
            finishOperation(serial, path, friendlyError(error));
    });
}

void BluetoothManager::forgetDevice(const QString &path)
{
    if (m_operationBusy)
        return;

    const int index = indexOfPath(path);
    if (index < 0)
        return;
    if (!m_devices.at(index).paired) {
        setError(tr("Only paired devices can be forgotten"));
        return;
    }
    if (m_adapterPath.isEmpty()) {
        setError(tr("Bluetooth adapter not found"));
        return;
    }

    const quint64 serial = beginOperation(path);
    setDeviceBusy(path, true, tr("Forgetting..."));

    QVariantList arguments;
    arguments << QVariant::fromValue(QDBusObjectPath(path));
    callMethod(m_adapterPath, QString::fromLatin1(kAdapterInterface),
               QStringLiteral("RemoveDevice"), arguments,
               [this, serial, path]() {
        if (!isOperationCurrent(serial))
            return;
        finishOperation(serial, path, QString());
        removeDevice(path);
    },
               [this, serial, path](const QString &error) {
        if (!isOperationCurrent(serial))
            return;
        if (error.contains(QStringLiteral("DoesNotExist"))) {
            finishOperation(serial, path, QString());
            removeDevice(path);
        } else {
            finishOperation(serial, path, friendlyError(error));
        }
    });
}

void BluetoothManager::pairDevice(const QString &path)
{
    const quint64 serial = beginOperation(path);
    setDeviceBusy(path, true, tr("Pairing..."));

    ensureAgent([this, serial, path](bool registered) {
        if (!isOperationCurrent(serial))
            return;
        if (!registered) {
            finishOperation(serial, path, tr("Could not register the pairing agent"));
            return;
        }

        callMethod(path, QString::fromLatin1(kDeviceInterface),
                   QStringLiteral("Pair"), QVariantList(),
                   [this, serial, path]() {
            if (!isOperationCurrent(serial))
                return;
            trustAndConnect(serial, path);
        },
                   [this, serial, path](const QString &error) {
            if (!isOperationCurrent(serial))
                return;

            /* The device may have been paired already (for example by a
             * previous attempt that failed after pairing succeeded). */
            if (error.contains(QStringLiteral("AlreadyExists"), Qt::CaseInsensitive) ||
                error.contains(QStringLiteral("AlreadyPaired"), Qt::CaseInsensitive)) {
                trustAndConnect(serial, path);
            } else {
                finishOperation(serial, path, friendlyError(error));
            }
        });
    });
}

void BluetoothManager::trustAndConnect(quint64 serial, const QString &path)
{
    if (!isOperationCurrent(serial))
        return;

    setDeviceBusy(path, true, tr("Trusting..."));
    trustDevice(path, [this, serial, path]() {
        if (!isOperationCurrent(serial))
            return;

        setDeviceBusy(path, true, tr("Connecting..."));
        callMethod(path, QString::fromLatin1(kDeviceInterface),
                   QStringLiteral("Connect"), QVariantList(),
                   [this, serial, path]() {
            if (!isOperationCurrent(serial))
                return;
            finishOperation(serial, path, QString());
        },
                   [this, serial, path](const QString &error) {
            if (!isOperationCurrent(serial))
                return;
            if (isAlreadyConnectedError(error))
                finishOperation(serial, path, QString());
            else
                finishOperation(serial, path, friendlyError(error));
        });
    });
}

void BluetoothManager::trustDevice(const QString &path, const SuccessCallback &onDone)
{
    setDBusProperty(path, QString::fromLatin1(kDeviceInterface),
                    QStringLiteral("Trusted"), true,
                    [onDone]() {
        if (onDone)
            onDone();
    },
                    [onDone](const QString &) {
        /* Trusting is best effort.  A paired device can still connect. */
        if (onDone)
            onDone();
    });
}

void BluetoothManager::ensureAgent(const std::function<void(bool)> &callback)
{
    if (!m_agentExported) {
        callback(false);
        return;
    }
    if (m_agentRegistered) {
        callback(true);
        return;
    }
    if (m_adapterPath.isEmpty()) {
        callback(false);
        return;
    }

    QVariantList arguments;
    arguments << QVariant::fromValue(
                     QDBusObjectPath(QString::fromLatin1(kAgentPath)))
              << QStringLiteral("NoInputNoOutput");

    /* AgentManager1 lives at /org/bluez, not on the adapter object. */
    callMethod(QString::fromLatin1(kAgentManagerPath),
               QString::fromLatin1(kAgentManagerInterface),
               QStringLiteral("RegisterAgent"), arguments,
               [this, callback]() {
        m_agentRegistered = true;

        QVariantList defaultArguments;
        defaultArguments << QVariant::fromValue(
            QDBusObjectPath(QString::fromLatin1(kAgentPath)));
        /* Wait for RequestDefaultAgent before pairing so that BlueZ has
         * already made this agent the default when Pair() arrives. */
        callMethod(QString::fromLatin1(kAgentManagerPath),
                   QString::fromLatin1(kAgentManagerInterface),
                   QStringLiteral("RequestDefaultAgent"), defaultArguments,
                   [callback]() {
            callback(true);
        },
                   [callback](const QString &) {
            /* Best effort: Pair() can still work with a registered agent. */
            callback(true);
        });
    },
               [this, callback](const QString &error) {
        if (error.contains(QStringLiteral("AlreadyExists"))) {
            m_agentRegistered = true;
            callback(true);
        } else {
            qWarning() << "RegisterAgent failed:" << error;
            callback(false);
        }
    });
}

void BluetoothManager::releaseAgent()
{
    if (!m_agentRegistered)
        return;

    m_agentRegistered = false;

    QVariantList arguments;
    arguments << QVariant::fromValue(
        QDBusObjectPath(QString::fromLatin1(kAgentPath)));
    callMethod(QString::fromLatin1(kAgentManagerPath),
               QString::fromLatin1(kAgentManagerInterface),
               QStringLiteral("UnregisterAgent"), arguments);
}

void BluetoothManager::setError(const QString &message)
{
    m_error = message;
    emit errorStringChanged();
    m_errorTimer->start(kErrorSeconds * 1000);
}

QString BluetoothManager::friendlyError(const QString &error) const
{
    const QString lower = error.toLower();

    if (lower.contains(QStringLiteral("alreadyconnected")))
        return tr("Already connected");
    if (lower.contains(QStringLiteral("notconnected")))
        return tr("Not connected");
    if (lower.contains(QStringLiteral("inprogress")))
        return tr("Another Bluetooth operation is in progress");
    if (lower.contains(QStringLiteral("doesnotexist")) ||
        lower.contains(QStringLiteral("unknownobject")))
        return tr("Device is no longer available");
    if (lower.contains(QStringLiteral("authentication")) ||
        lower.contains(QStringLiteral("notauthorized")))
        return tr("Pairing was rejected");
    if (lower.contains(QStringLiteral("connectionattemptfailed")) ||
        lower.contains(QStringLiteral("timeout")))
        return tr("Connection failed. Is the device in range?");
    if (lower.contains(QStringLiteral("notready")))
        return tr("Bluetooth is not ready");
    if (lower.contains(QStringLiteral("failed")))
        return tr("Bluetooth operation failed");

    const QString lastPart = error.section(QLatin1Char(':'), -1).trimmed();
    return lastPart.isEmpty() ? error : lastPart;
}
