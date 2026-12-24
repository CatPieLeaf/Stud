#include "client_notifications.h"

#include "notifications.h"
#include "stud/settings.h"
#include "stud/stud_paths.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QHash>
#include <QLocalServer>
#include <QLocalSocket>
#include <QPointer>
#include <QVariantMap>

#include <algorithm>
#include <cstdio>

namespace stud::ui::client_notifications {

namespace {

// What Rosemary separates a message's fields with, and ends one with.
constexpr char kField = '\x1f', kEnd = '\0';
constexpr auto kOpened = "com.apple.UNNotificationDefaultActionIdentifier";
constexpr auto kDismissed = "com.apple.UNNotificationDismissActionIdentifier";

const QString kService = QStringLiteral("org.freedesktop.Notifications");
const QString kPath = QStringLiteral("/org/freedesktop/Notifications");
const QString kPortalService = QStringLiteral("org.freedesktop.portal.Desktop");
const QString kPortalPath = QStringLiteral("/org/freedesktop/portal/desktop");
const QString kPortal = QStringLiteral("org.freedesktop.portal.Notification");

// Names and texts are the user's friends' and never logged.
class Server : public QLocalServer {
    Q_OBJECT
public:
    explicit Server(QObject* parent) : QLocalServer(parent), portal_(stud::config::in_flatpak()) {
        setSocketOptions(UserAccessOption);
        connect(this, &QLocalServer::newConnection, this, [this] {
            while (QLocalSocket* client = nextPendingConnection()) {
                connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
                connect(client, &QLocalSocket::readyRead, this, [this, client] { read(client); });
                read(client);
            }
        });
        QDBusConnection bus = QDBusConnection::sessionBus();
        if (portal_) {
            bus.connect(kPortalService, kPortalPath, kPortal, QStringLiteral("ActionInvoked"), this,
                        SLOT(portalAction(QString, QString, QVariantList)));
        } else {
            bus.connect(kService, kPath, kService, QStringLiteral("ActionInvoked"), this, SLOT(action(uint, QString)));
            bus.connect(kService, kPath, kService, QStringLiteral("NotificationClosed"), this, SLOT(closed(uint, uint)));
        }
    }

private slots:
    void action(uint id, const QString& name) { answer(QString::number(id), name); }
    // 2: dismissed by the user. One that only timed out may still be answered from the history.
    void closed(uint id, uint reason) {
        if (reason == 2) answer(QString::number(id), QString::fromLatin1(kDismissed));
        else if (reason == 3) shown_.remove(QString::number(id));
    }
    void portalAction(const QString& id, const QString& name, const QVariantList&) { answer(id, name); }

private:
    struct Shown {
        QPointer<QLocalSocket> client;
        QString identifier;
    };

    void read(QLocalSocket* client) {
        QByteArray text = client->property("rest").toByteArray() + client->readAll();
        qsizetype end;
        while ((end = text.indexOf(kEnd)) >= 0) {
            const QStringList fields = QString::fromUtf8(text.left(end)).split(QLatin1Char(kField));
            text.remove(0, end + 1);
            if (fields.first() == QLatin1String("add") && fields.size() >= 6) show(client, fields);
            else if (fields.first() == QLatin1String("remove") && fields.size() == 2) withdraw(client, fields[1]);
        }
        client->setProperty("rest", text);
    }

    // The desktop's id for what `client` calls `identifier`.
    QString id_of(QLocalSocket* client, const QString& identifier) const {
        for (auto it = shown_.begin(); it != shown_.end(); ++it) {
            if (it->client == client && it->identifier == identifier) return it.key();
        }
        return {};
    }

    void show(QLocalSocket* client, const QStringList& fields) {
        const QString& title = fields[2];
        QStringList lines{fields[3], fields[4]};
        lines.removeAll(QString());
        const QString body = lines.join(QLatin1Char('\n'));
        if (show_in_client(title, body)) return;
        const QString before = id_of(client, fields[1]);
        if (portal_) {
            const QString id = before.isEmpty() ? QStringLiteral("roblox-%1").arg(sent_++) : before;
            shown_.insert(id, {client, fields[1]});
            // ponytail: no picture or buttons through the portal, where a click still opens it;
            // both need types of their own over D-Bus.
            QDBusMessage call = QDBusMessage::createMethodCall(kPortalService, kPortalPath, kPortal,
                                                               QStringLiteral("AddNotification"));
            call << id
                 << QVariantMap{{QStringLiteral("title"), title},
                                {QStringLiteral("body"), body},
                                {QStringLiteral("default-action"), QString::fromLatin1(kOpened)}};
            QDBusConnection::sessionBus().asyncCall(call);
            return;
        }
        QStringList actions{QStringLiteral("default"), QCoreApplication::translate("stud::ui::client_notifications", "Open")};
        actions += fields.mid(6, (fields.size() - 6) / 2 * 2);
        QDBusMessage call = QDBusMessage::createMethodCall(kService, kPath, kService, QStringLiteral("Notify"));
        // Servers take markup in the body; this is text.
        call << QStringLiteral("Roblox") << before.toUInt() << fields[5] << title << body.toHtmlEscaped() << actions
             << QVariantMap{{QStringLiteral("desktop-entry"), QStringLiteral(STUD_APP_ID ".player")}} << -1;
        auto* reply = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
        connect(reply, &QDBusPendingCallWatcher::finished, this,
                [this, reply, client = QPointer<QLocalSocket>(client), identifier = fields[1]] {
                    reply->deleteLater();
                    const QDBusPendingReply<uint> id = *reply;
                    if (id.isError()) {
                        std::fprintf(stderr, "stud: could not show a notification from Roblox: %s\n",
                                     qPrintable(id.error().message()));
                    } else {
                        shown_.insert(QString::number(id.value()), {client, identifier});
                    }
                });
    }

    void withdraw(QLocalSocket* client, const QString& identifier) {
        const QString id = id_of(client, identifier);
        if (id.isEmpty()) return;
        shown_.remove(id);
        QDBusMessage call = portal_ ? QDBusMessage::createMethodCall(kPortalService, kPortalPath, kPortal,
                                                                     QStringLiteral("RemoveNotification"))
                                    : QDBusMessage::createMethodCall(kService, kPath, kService,
                                                                     QStringLiteral("CloseNotification"));
        call << (portal_ ? QVariant(id) : QVariant(id.toUInt()));
        QDBusConnection::sessionBus().asyncCall(call);
    }

    void answer(const QString& id, const QString& action) {
        const Shown shown = shown_.take(id);
        if (shown.client == nullptr) return;
        const QString name = action == QLatin1String("default") ? QString::fromLatin1(kOpened) : action;
        shown.client->write((QStringLiteral("response") + QLatin1Char(kField) + shown.identifier + QLatin1Char(kField) + name).toUtf8() + kEnd);
    }

    bool portal_;
    uint sent_ = 0;
    QHash<QString, Shown> shown_;
};

}

QString socket_path(bool studio) {
    return QString::fromStdString(stud::paths::runtime_dir()) +
           (studio ? QStringLiteral("/studio-notifications") : QStringLiteral("/roblox-notifications"));
}

void listen(bool studio) {
    static Server* server = nullptr;
    if (server != nullptr) return;
    server = new Server(qApp);
    QDir().mkpath(QString::fromStdString(stud::paths::runtime_dir()));
    QLocalServer::removeServer(socket_path(studio));
    if (!server->listen(socket_path(studio))) {
        std::fprintf(stderr, "stud: could not listen for Roblox's notifications: %s\n", qPrintable(server->errorString()));
    }
}

}

#include "client_notifications.moc"
