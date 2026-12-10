#include <DiscoverBackendsFactory.h>
#include <Transaction/Transaction.h>
#include <Transaction/TransactionModel.h>
#include <resources/AbstractResourcesBackend.h>

#include <QDebug>
#include <QEventLoop>
#include <QGuiApplication>
#include <QTimer>
#include <QUrl>

using namespace Qt::StringLiterals;

static QVector<StreamResult> search(AbstractResourcesBackend *backend,
                                    const AbstractResourcesBackend::Filters &filter)
{
    QEventLoop loop;
    QVector<StreamResult> results;
    auto *stream = backend->search(filter);
    QObject::connect(stream, &ResultsStream::resourcesFound, &loop,
                     [&results](const QVector<StreamResult> &found) { results += found; });
    QObject::connect(stream, &QObject::destroyed, &loop, &QEventLoop::quit);
    QTimer::singleShot(10000, &loop, [&loop] { loop.exit(1); });
    if (loop.exec() != 0)
        qFatal("BND search timed out");
    return results;
}

static void waitForTransaction(Transaction *transaction)
{
    QEventLoop loop;
    Transaction::Status result = Transaction::SetupStatus;
    QObject::connect(transaction, &Transaction::statusChanged, &loop,
                     [&loop, &result](Transaction::Status status) {
        if (status >= Transaction::DoneStatus) {
            result = status;
            loop.quit();
        }
    });
    QObject::connect(transaction, &Transaction::passiveMessage, &loop,
                     [](const QString &message) { qWarning().noquote() << message; });
    TransactionModel::global()->addTransaction(transaction);
    QTimer::singleShot(10000, &loop, &QEventLoop::quit);
    loop.exec();
    if (result != Transaction::DoneStatus)
        qFatal("BND transaction failed or timed out with status %d", int(result));
}

int main(int argc, char **argv)
{
    QGuiApplication application(argc, argv);
    if (application.arguments().size() != 2)
        qFatal("Expected a path to the test BND package");

    const auto backends = DiscoverBackendsFactory().backend(u"bnd-backend"_s);
    if (backends.size() != 1 || !backends.front()->isValid())
        qFatal("Discover failed to load the BND backend or find the BND CLI");
    auto *backend = backends.front();
    QObject::connect(backend, &AbstractResourcesBackend::passiveMessage, &application,
                     [](const QString &message) { qWarning().noquote() << message; });

    AbstractResourcesBackend::Filters localPackage;
    localPackage.resourceUrl = QUrl::fromLocalFile(application.arguments().at(1));
    const auto results = search(backend, localPackage);
    if (results.size() != 1)
        qFatal("Discover failed to open the test BND package");
    auto *resource = results.front().resource;
    if (resource->packageName() != u"bnd-ci"_s || resource->state() != AbstractResource::None)
        qFatal("Unexpected BND resource ID or initial state");

    AbstractResourcesBackend::Filters installed;
    installed.state = AbstractResource::Installed;
    waitForTransaction(backend->installApplication(resource));
    if (resource->state() != AbstractResource::Installed || resource->installedVersion() != u"1.0"_s ||
        search(backend, installed).size() != 1)
        qFatal("The installed BND package is missing from Discover");

    waitForTransaction(backend->removeApplication(resource));
    if (resource->state() != AbstractResource::None || !search(backend, installed).isEmpty())
        qFatal("Discover still lists the removed BND package as installed");
    return 0;
}
