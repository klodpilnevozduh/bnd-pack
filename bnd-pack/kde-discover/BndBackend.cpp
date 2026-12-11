/* SPDX-License-Identifier: GPL-2.0-or-later */

#include <resources/AbstractResourcesBackend.h>
#include <resources/StandardBackendUpdater.h>
#include <Transaction/Transaction.h>

#include <KDesktopFile>
#include <QCoreApplication>
#include <QDate>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>
#include <utility>

using namespace Qt::StringLiterals;

namespace {
QString findBnd()
{
#ifdef BND_COMMAND
    const QFileInfo command(QString::fromUtf8(BND_COMMAND));
    return command.isFile() && command.isExecutable() ? command.absoluteFilePath() : QString{};
#else
    const QFileInfo local(QDir::home().filePath(u".local/bin/bnd"_s));
    if (local.isFile() && local.isExecutable())
        return local.absoluteFilePath();
    return QStandardPaths::findExecutable(u"bnd"_s);
#endif
}

QString dataDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
}

QString appDir(const QString &id)
{
    return dataDir() + u"/bnd/apps/"_s + id;
}

bool validId(const QString &id)
{
    static const QRegularExpression pattern(u"\\A[a-z0-9][a-z0-9._-]{0,199}\\z"_s);
    return pattern.match(id).hasMatch();
}

QString desktopId(const QString &id)
{
    return u"bnd-"_s + id + u".desktop"_s;
}

QString trBnd(const char *text)
{
    return QCoreApplication::translate("BndBackend", text);
}

QString processFailure(QProcess *process, const char *fallback)
{
    const auto diagnostic = QString::fromUtf8(process->readAllStandardError()).trimmed();
    return diagnostic.isEmpty() ? trBnd(fallback) : diagnostic;
}

QJsonObject installedManifest(const QString &id)
{
    if (!validId(id))
        return {};
    QFile file(appDir(id) + u"/.bnd-manifest.json"_s);
    if (file.open(QIODevice::ReadOnly)) {
        constexpr qint64 maxManifestSize = 65536;
        const auto contents = file.read(maxManifestSize + 1);
        if (contents.size() > maxManifestSize)
            return {};
        const auto manifest = QJsonDocument::fromJson(contents).object();
        return manifest.value("id"_L1).toString() == id ? manifest : QJsonObject{};
    }
    const auto launcher = dataDir() + u"/applications/"_s + desktopId(id);
    if (!QFileInfo(appDir(id)).isDir() || !QFileInfo(launcher).isFile())
        return {};
    return {{u"id"_s, id}, {u"name"_s, KDesktopFile(launcher).readName()}};
}

class BndResource final : public AbstractResource
{
public:
    BndResource(AbstractResourcesBackend *parent, const QJsonObject &manifest, QString archive)
        : AbstractResource(parent)
        , id(manifest.value("id"_L1).toString())
        , file(std::move(archive))
        , title(manifest.value("name"_L1).toString(id))
        , packageVersion(manifest.value("version"_L1).toString())
    {
    }

    QString name() const override { return title; }
    QString packageName() const override { return id; }
    QString appstreamId() const override { return desktopId(id); }
    QString comment() override { return trBnd("BND application"); }
    QString longDescription() override { return trBnd("A local application managed by BND."); }
    QString section() override { return {}; }
    QString origin() const override { return u"BND"_s; }
    QString author() const override { return {}; }
    QString sourceIcon() const override { return u"package-x-generic"_s; }
    QDate releaseDate() const override { return {}; }
    QJsonArray licenses() override { return {}; }
    bool hasCategory(const QString &) const override { return false; }
    QList<PackageState> addonsInformation() override { return {}; }
    Type type() const override { return Application; }
    quint64 size() override { return file.isEmpty() ? 0 : QFileInfo(file).size(); }
    QString installedVersion() const override { return installedManifest(id).value("version"_L1).toString(); }
    QString availableVersion() const override { return packageVersion; }
    QUrl url() const override { return QUrl(u"appstream://"_s + appstreamId()); }
    void fetchChangelog() override { Q_EMIT changelogFetched({}); }

    State state() override
    {
        if (!installedManifest(id).isEmpty())
            return Installed;
        return file.isEmpty() || !QFileInfo(file).isFile() ? Broken : None;
    }

    QVariant icon() const override
    {
        const auto launcher = dataDir() + u"/applications/"_s + desktopId(id);
        if (QFileInfo(launcher).isFile()) {
            const auto icon = KDesktopFile(launcher).readIcon();
            if (QDir::isAbsolutePath(icon) && QFileInfo(icon).isFile())
                return QIcon(icon);
            if (!icon.isEmpty())
                return icon;
        }
        return u"application-x-executable"_s;
    }

    bool canExecute() const override { return !installedManifest(id).isEmpty(); }
    void invokeApplication() const override
    {
        if (!canExecute())
            return;
        const auto command = findBnd();
        if (command.isEmpty() || !QProcess::startDetached(command, {u"run"_s, id}))
            Q_EMIT backend()->passiveMessage(trBnd("Unable to start BND."));
    }

    void refresh()
    {
        Q_EMIT stateChanged();
        Q_EMIT versionsChanged();
        Q_EMIT iconChanged();
    }

    const QString id;
    const QString file;
    const QString title;
    const QString packageVersion;
};

class BndTransaction final : public Transaction
{
public:
    BndTransaction(BndResource *app, Role role)
#ifdef BND_DISCOVER_TRANSACTION_PARENT
        : Transaction(nullptr, app, role)
#else
        : Transaction(app, role)
#endif
    {
        setCancellable(false);
        QTimer::singleShot(0, this, [this, app, role] {
            const auto command = findBnd();
            if (command.isEmpty()) {
                Q_EMIT passiveMessage(trBnd("Install BND in ~/.local/bin or add bnd to PATH."));
                setStatus(DoneWithErrorStatus);
                return;
            }
            QStringList args;
            if (role == InstallRole) {
                if (app->file.isEmpty() || app->packageVersion.isEmpty()) {
                    Q_EMIT passiveMessage(trBnd("Open a .bnd file to install this application."));
                    setStatus(DoneWithErrorStatus);
                    return;
                }
                args = {u"install"_s, u"--gui"_s, u"--expected-id"_s, app->id,
                        u"--expected-version"_s, app->packageVersion, u"--"_s, app->file};
            } else {
                args = {u"remove"_s, app->id};
            }
            setStatus(CommittingStatus);
            auto *process = new QProcess(this);
            connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
                if (error == QProcess::FailedToStart) {
                    Q_EMIT passiveMessage(process->errorString());
                    setStatus(DoneWithErrorStatus);
                }
            });
            connect(process, &QProcess::finished, this, [this, app, process](int code, QProcess::ExitStatus status) {
                if (status != QProcess::NormalExit || code != 0) {
                    Q_EMIT passiveMessage(processFailure(process, "The BND command failed."));
                    app->refresh();
                    setStatus(DoneWithErrorStatus);
                    return;
                }
                app->refresh();
#ifdef BND_DISCOVER_LEGACY_FETCHING
                Q_EMIT app->backend()->allDataChanged({});
#else
                Q_EMIT app->backend()->contentsChanged();
#endif
                setProgress(100);
                setStatus(DoneStatus);
            });
            process->setStandardInputFile(QProcess::nullDevice());
            process->start(command, args);
        });
    }

    void cancel() override {}
};
}

class BndBackend final : public AbstractResourcesBackend
{
public:
    explicit BndBackend(QObject *parent = nullptr)
        : AbstractResourcesBackend(parent)
        , updater(new StandardBackendUpdater(this))
    {
    }

    bool isValid() const override { return !findBnd().isEmpty(); }
    bool hasApplications() const override { return true; }
    QString displayName() const override { return u"BND"_s; }
    AbstractReviewsBackend *reviewsBackend() const override { return nullptr; }
    AbstractBackendUpdater *backendUpdater() const override { return updater; }
    int updatesCount() const override { return 0; }
#ifdef BND_DISCOVER_LEGACY_FETCHING
    bool isFetching() const override { return false; }
#endif
    int fetchingUpdatesProgress() const override { return 100; }
    void checkForUpdates() override {}

    ResultsStream *search(const Filters &filter) override
    {
        if (filter.resourceUrl.isLocalFile()) {
            const auto path = filter.resourceUrl.toLocalFile();
            if (path.endsWith(".bnd"_L1, Qt::CaseInsensitive) && QFileInfo(path).isFile())
                return openPackage(path);
            return new ResultsStream(u"BND"_s, {});
        }

        QVector<StreamResult> found;
        const bool byId = filter.resourceUrl.scheme() == "appstream"_L1;
        if (byId || filter.state == AbstractResource::Installed || !filter.search.isEmpty()) {
            const auto ids = QDir(dataDir() + u"/bnd/apps"_s).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
            for (const auto &id : ids) {
                const auto manifest = installedManifest(id);
                if (manifest.isEmpty())
                    continue;
                if (byId) {
                    QString requested = filter.resourceUrl.host();
                    if (requested.isEmpty())
                        requested = filter.resourceUrl.path();
                    if (requested != desktopId(id) && requested != id)
                        continue;
                } else if (!filter.search.isEmpty() &&
                           !desktopId(id).contains(filter.search, Qt::CaseInsensitive) &&
                           !manifest.value("name"_L1).toString().contains(filter.search, Qt::CaseInsensitive)) {
                    continue;
                }
                found.append(StreamResult(resource(manifest, {})));
            }
        }
        return new ResultsStream(u"BND"_s, found);
    }

    Transaction *installApplication(AbstractResource *app, const AddonList &) override
    {
        return new BndTransaction(static_cast<BndResource *>(app), Transaction::InstallRole);
    }

    Transaction *installApplication(AbstractResource *app) override
    {
        return installApplication(app, {});
    }

    Transaction *removeApplication(AbstractResource *app) override
    {
        return new BndTransaction(static_cast<BndResource *>(app), Transaction::RemoveRole);
    }

private:
    BndResource *resource(const QJsonObject &manifest, const QString &archive)
    {
        const auto version = manifest.value("version"_L1).toString();
        const auto id = manifest.value("id"_L1).toString();
        const auto key = archive + u'\n' + id + u'\n' + version;
        auto *&app = resources[key];
        if (app == nullptr)
            app = new BndResource(this, manifest, archive);
        return app;
    }

    ResultsStream *openPackage(const QString &path)
    {
        auto *stream = new ResultsStream(u"BND package"_s);
        auto *process = new QProcess(stream);
        connect(process, &QProcess::errorOccurred, stream, [this, stream, process](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart) {
                Q_EMIT passiveMessage(process->errorString());
                stream->deleteLater();
            }
        });
        connect(process, &QProcess::finished, stream, [this, stream, process, path](int code, QProcess::ExitStatus status) {
            const auto manifest = QJsonDocument::fromJson(process->readAllStandardOutput()).object();
            if (status == QProcess::NormalExit && code == 0 &&
                validId(manifest.value("id"_L1).toString()) && !manifest.value("version"_L1).toString().isEmpty()) {
                Q_EMIT stream->resourcesFound({StreamResult(resource(manifest, path))});
            } else {
                Q_EMIT passiveMessage(processFailure(process, "Unable to read the BND package."));
            }
            stream->deleteLater();
        });
        process->setStandardInputFile(QProcess::nullDevice());
        QTimer::singleShot(0, stream, [this, stream, process, path] {
            const auto command = findBnd();
            if (command.isEmpty()) {
                Q_EMIT passiveMessage(trBnd("Install BND in ~/.local/bin or add bnd to PATH."));
                stream->deleteLater();
                return;
            }
            process->start(command, {u"inspect"_s, path});
        });
        return stream;
    }

    StandardBackendUpdater *const updater;
    QHash<QString, BndResource *> resources;
};

DISCOVER_BACKEND_PLUGIN(BndBackend)
#include "BndBackend.moc"
