#include "QCefContextPrivate.h"

#pragma region qt_headers
#include <QDebug>
#include <QMetaEnum>
#include <QStringList>
#include <QThread>
#pragma endregion

#pragma region cef_headers
#include <include/cef_origin_whitelist.h>
#pragma endregion

#include <QCefContext.h>

#include "CCefAppDelegate.h"

#include "QCefConfigPrivate.h"
#include "QCefViewPrivate.h"

const int64_t kCefWorkerIntervalMs = (1000 / 60); // 60 fps

namespace {
QString
initializationErrorKey(QCefContext::InitializationError error)
{
  const auto metaEnum = QMetaEnum::fromType<QCefContext::InitializationError>();
  const char* key = metaEnum.valueToKey(static_cast<int>(error));
  return key ? QString::fromLatin1(key) : QString::number(static_cast<int>(error));
}

QString
initializationStageKey(QCefContext::InitializationStage stage)
{
  const auto metaEnum = QMetaEnum::fromType<QCefContext::InitializationStage>();
  const char* key = metaEnum.valueToKey(static_cast<int>(stage));
  return key ? QString::fromLatin1(key) : QString::number(static_cast<int>(stage));
}

QString
quotedDiagnosticValue(const QString& value)
{
  return QStringLiteral("\"%1\"").arg(value);
}
} // namespace

QCefContextPrivate::QCefContextPrivate(QCoreApplication* app, int argc, char** argv)
  : argc_(argc)
  , argv_(argv)
  , config_(nullptr)
{
  cefWorkerTimer_.setTimerType(Qt::PreciseTimer);
  connect(&cefWorkerTimer_, SIGNAL(timeout()), this, SLOT(performCefLoopWork()));
  connect(app, SIGNAL(aboutToQuit()), this, SLOT(onAboutToQuit()));
}

QCefContextPrivate::~QCefContextPrivate()
{
  disconnect(&cefWorkerTimer_, SIGNAL(timeout()), this, SLOT(performCefLoopWork()));
  disconnect(SIGNAL(aboutToQuit()), this, SLOT(onAboutToQuit()));
}

CefRefPtr<CefViewBrowserApp>
QCefContextPrivate::getCefApp()
{
  return pApp_;
}

bool
QCefContextPrivate::isCefAvailable() const
{
  return cefAvailable_;
}

QCefContext::InitializationError
QCefContextPrivate::cefInitializationError() const
{
  return cefInitializationDiagnostics_.error;
}

QCefContext::InitializationDiagnostics
QCefContextPrivate::cefInitializationDiagnostics() const
{
  return cefInitializationDiagnostics_;
}

QString
QCefContextPrivate::cefInitializationDiagnosticsString() const
{
  const auto& diagnostics = cefInitializationDiagnostics_;
  QStringList fields;
  fields << QStringLiteral("error=%1").arg(initializationErrorKey(diagnostics.error));
  fields << QStringLiteral("stage=%1").arg(initializationStageKey(diagnostics.failedStage));

  if (!diagnostics.runtimeDirectory.isEmpty())
    fields << QStringLiteral("runtimeDirectory=%1").arg(quotedDiagnosticValue(diagnostics.runtimeDirectory));
  if (!diagnostics.libCefPath.isEmpty())
    fields << QStringLiteral("libCefPath=%1").arg(quotedDiagnosticValue(diagnostics.libCefPath));
  if (!diagnostics.osVersion.isEmpty())
    fields << QStringLiteral("osVersion=%1").arg(quotedDiagnosticValue(diagnostics.osVersion));

  if (diagnostics.win32ErrorCode != 0 ||
      diagnostics.failedStage == QCefContext::InitializationStage::RuntimeProbe) {
    fields << QStringLiteral("win32Error=%1").arg(diagnostics.win32ErrorCode);
    if (!diagnostics.win32ErrorMessage.isEmpty())
      fields << QStringLiteral("win32ErrorMessage=%1").arg(quotedDiagnosticValue(diagnostics.win32ErrorMessage));
  }

  if (!diagnostics.message.isEmpty())
    fields << QStringLiteral("message=%1").arg(quotedDiagnosticValue(diagnostics.message));

  return fields.join(QLatin1Char(' '));
}

QString
QCefContextPrivate::initializationErrorSummary() const
{
  switch (cefInitializationDiagnostics_.error) {
    case QCefContext::InitializationError::None:
      return QString();
    case QCefContext::InitializationError::OperatingSystemUnsupported:
      return config_ ? config_->unsupportedMessage() : QString();
    case QCefContext::InitializationError::RuntimeLoadFailed:
      return QStringLiteral("The CEF runtime library could not be loaded");
    case QCefContext::InitializationError::RuntimeInitializationFailed:
      return QStringLiteral("The CEF runtime library was loaded but could not be initialized");
  }

  return QStringLiteral("The CEF runtime is not available");
}

QString
QCefContextPrivate::unsupportedPlaceholderMessage() const
{
  // The message configured by the host application describes the case of an
  // unsupported operating system, it applies to that case only. For runtime
  // failures paint the same structured diagnostics which are written to the
  // log into the QCefView widget itself, so that they can be read without a
  // debugger or a Qt message handler.
  switch (cefInitializationDiagnostics_.error) {
    case QCefContext::InitializationError::None:
      return QString();
    case QCefContext::InitializationError::OperatingSystemUnsupported:
      return config_ ? config_->unsupportedMessage() : QString();
    case QCefContext::InitializationError::RuntimeLoadFailed:
    case QCefContext::InitializationError::RuntimeInitializationFailed:
      return cefInitializationDiagnosticsString();
  }

  return QStringLiteral("The CEF runtime is not available");
}

bool
QCefContextPrivate::initialize(const QCefConfig* config)
{
  config_ = config;
  cefInitializationDiagnostics_ = QCefContext::InitializationDiagnostics{};

  // initialize CEF
  cefAvailable_ = initializeCef(config);
  if (!cefAvailable_) {
    // The CEF runtime is not usable on this system (for example Windows
    // 7/8/8.1 or a missing/incompatible CEF deployment). This is not fatal,
    // the QCefView instances will display an unsupported placeholder instead
    // of web content.
    if (cefInitializationDiagnostics_.error == QCefContext::InitializationError::None) {
      // the platform implementation did not report a reason
      cefInitializationDiagnostics_.error = QCefContext::InitializationError::RuntimeInitializationFailed;
      cefInitializationDiagnostics_.failedStage = QCefContext::InitializationStage::RuntimeInitialization;
    }

    cefInitializationDiagnostics_.message = initializationErrorSummary();

    qWarning().noquote() << "Failed to initialize CEF, QCefView will run in unsupported mode:"
                         << cefInitializationDiagnosticsString();
    return false;
  }

  // start message pump timer
  if (!config_->standaloneMessageLoopEnabled().toBool()) {
    cefWorkerTimer_.start(kCefWorkerIntervalMs);
  }

  return true;
}

const QCefConfig*
QCefContextPrivate::cefConfig() const
{
  return config_;
}

void
QCefContextPrivate::addLocalFolderResource(const QString& path, const QString& url, int priority /*= 0*/)
{
  if (!isCefAvailable()) {
    // no application object to register the resource on
    qWarning() << "CEF is not available, skip adding the local folder resource";
    return;
  }

  pApp_->AddLocalFolderResource(path.toStdString(), url.toStdString(), priority);
}

void
QCefContextPrivate::addArchiveResource(const QString& path,
                                       const QString& url,
                                       const QString& password /*= ""*/,
                                       int priority /*= 0*/)
{
  if (!isCefAvailable()) {
    // no application object to register the resource on
    qWarning() << "CEF is not available, skip adding the archive resource";
    return;
  }

  pApp_->AddArchiveResource(path.toStdString(), url.toStdString(), password.toStdString(), priority);
}

bool
QCefContextPrivate::addGlobalCookie(const std::string& name,
                                    const std::string& value,
                                    const std::string& domain,
                                    const std::string& url)
{
  if (!isCefAvailable()) {
    qWarning() << "CEF is not available, skip adding the global cookie";
    return false;
  }

  CefCookie cookie;
  CefString(&cookie.name).FromString(name);
  CefString(&cookie.value).FromString(value);
  CefString(&cookie.domain).FromString(domain);
  return CefCookieManager::GetGlobalManager(nullptr)->SetCookie(CefString(url), cookie, nullptr);
}

bool
QCefContextPrivate::deleteAllCookies()
{
  if (!isCefAvailable()) {
    qWarning() << "CEF is not available, skip deleting all cookies";
    return false;
  }

  return CefCookieManager::GetGlobalManager(nullptr)->DeleteCookies(CefString(), CefString(), nullptr);
}

bool
QCefContextPrivate::addCrossOriginWhitelistEntry(const QString& sourceOrigin,
                                                 const QString& targetSchema,
                                                 const QString& targetDomain,
                                                 bool allowTargetSubdomains)
{
  if (!isCefAvailable()) {
    qWarning() << "CEF is not available, skip adding the cross origin whitelist entry";
    return false;
  }

  CefString source(sourceOrigin.toStdString());
  CefString schema(targetSchema.toStdString());
  CefString domain(targetDomain.toStdString());
  return CefAddCrossOriginWhitelistEntry(source, schema, domain, allowTargetSubdomains);
}

bool
QCefContextPrivate::removeCrossOriginWhitelistEntry(const QString& sourceOrigin,
                                                    const QString& targetSchema,
                                                    const QString& targetDomain,
                                                    bool allowTargetSubdomains)
{
  if (!isCefAvailable()) {
    qWarning() << "CEF is not available, skip removing the cross origin whitelist entry";
    return false;
  }

  CefString source(sourceOrigin.toStdString());
  CefString schema(targetSchema.toStdString());
  CefString domain(targetDomain.toStdString());
  return CefRemoveCrossOriginWhitelistEntry(source, schema, domain, allowTargetSubdomains);
}

bool
QCefContextPrivate::clearCrossOriginWhitelistEntry()
{
  if (!isCefAvailable()) {
    qWarning() << "CEF is not available, skip clearing the cross origin whitelist";
    return false;
  }

  return CefClearCrossOriginWhitelist();
}

void
QCefContextPrivate::uninitialize()
{
  // cleanup CEF
  uninitializeCef();
}

void
QCefContextPrivate::scheduleCefLoopWork(int64_t delayMs)
{
  // calculate the effective delay number
  auto delay = qMax((int64_t)0, qMin(delayMs, kCefWorkerIntervalMs));
  QTimer::singleShot(static_cast<int>(delay), this, SLOT(performCefLoopWork()));
}

void
QCefContextPrivate::onAboutToQuit()
{
  if (!pApp_) {
    return;
  }

  // close all live browsers
  QCefViewPrivate::destroyAllInstance();

  // check whether can exit now
  if (!pApp_->IsSafeToExit()) {
    // launch an event loop to wait for the clean process
    // of CEF browsers resource
    QEventLoop exitCleanLoop;

    // create an idle timer to check whether the CEF resource has been
    // cleaned up. If yes then exit the event loop to continue the
    // application exit process
    QTimer exitCheckTimer;
    connect(&exitCheckTimer, &QTimer::timeout, [&]() {
      // if all browser were closed and there is only one reference to the
      // CefBrowserClient object (only referred by QCefContextPrivate instance),
      // we can quit safely
      if (pApp_->IsSafeToExit())
        exitCleanLoop.quit();
    });

    // start the timer
    exitCheckTimer.start(0);

    // enter the event loop
    exitCleanLoop.exec();
  }
}

void
QCefContextPrivate::performCefLoopWork()
{
  if (!cefAvailable_) {
    return;
  }

  // process cef work
  CefDoMessageLoopWork();
}
