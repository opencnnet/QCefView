#pragma once

#pragma region stl_headers
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#pragma endregion

#pragma region qt_headers
#include <QCoreApplication>
#include <QList>
#include <QObject>
#include <QTimer>
#pragma endregion

#include <QCefContext.h>

#include <CefViewBrowserApp.h>
#include <CefViewBrowserClient.h>

#include "CCefAppDelegate.h"
#include "QCefConfigPrivate.h"

/// <summary>
///
/// </summary>
class QCefContextPrivate : public QObject
{
  Q_OBJECT

private:
  /// <summary>
  ///
  /// </summary>
  int argc_;

  /// <summary>
  ///
  /// </summary>
  char** argv_;

  /// <summary>
  ///
  /// </summary>
  const QCefConfig* config_;

  /// <summary>
  ///
  /// </summary>
  QTimer cefWorkerTimer_;

#if defined(Q_OS_WINDOWS)
  /// <summary>
  ///
  /// </summary>
  HANDLE windowsJobHandle_ = nullptr;

  /// <summary>
  ///
  /// </summary>
  QString windowsJobName_;
#endif

  /// <summary>
  ///
  /// </summary>
  CefRefPtr<CefViewBrowserApp> pApp_;

  /// <summary>
  ///
  /// </summary>
  CCefAppDelegate::RefPtr pAppDelegate_;

  /// <summary>
  /// Whether the CEF runtime has been initialized successfully. It stays false
  /// when the CEF binaries are not usable on the current system (for example
  /// Windows 7/8/8.1), in which case the QCefView instances display an
  /// unsupported placeholder instead of web content.
  /// </summary>
  bool cefAvailable_ = false;

  /// <summary>
  /// The failure stage, searched path, Win32 error and message of the last
  /// initialization attempt. error stays None when the runtime has been
  /// initialized successfully.
  /// </summary>
  QCefContext::InitializationDiagnostics cefInitializationDiagnostics_;

public:
  /// <summary>
  ///
  /// </summary>
  QCefContextPrivate(QCoreApplication* app, int argc, char** argv);

  /// <summary>
  ///
  /// </summary>
  ~QCefContextPrivate();

  /// <summary>
  ///
  /// </summary>
  /// <returns></returns>
  CefRefPtr<CefViewBrowserApp> getCefApp();

  /// <summary>
  /// Indicates whether the CEF runtime is available on the current system
  /// </summary>
  /// <returns>True if CEF is available; otherwise false</returns>
  bool isCefAvailable() const;

  /// <summary>
  /// Gets the reason why the CEF runtime is not available
  /// </summary>
  /// <returns>The initialization error</returns>
  QCefContext::InitializationError cefInitializationError() const;

  /// <summary>
  /// Gets the structured diagnostics of the last initialization attempt
  /// </summary>
  /// <returns>The diagnostics</returns>
  QCefContext::InitializationDiagnostics cefInitializationDiagnostics() const;

  /// <summary>
  /// Formats the structured diagnostics as a single key=value log line
  /// </summary>
  /// <returns>The diagnostic log line</returns>
  QString cefInitializationDiagnosticsString() const;

  /// <summary>
  /// Gets the short text which summarizes why the CEF runtime is unavailable
  /// </summary>
  /// <returns>
  /// The message set by the host application when the operating system is not
  /// supported, a short message for any other failure
  /// </returns>
  QString initializationErrorSummary() const;

  /// <summary>
  /// Gets the text which the QCefView instances paint when the CEF runtime is
  /// not available. Runtime load and initialization failures display the full
  /// structured diagnostics; an unsupported operating system displays the
  /// message configured by the host application.
  /// </summary>
  /// <returns>The placeholder text</returns>
  QString unsupportedPlaceholderMessage() const;

  /// <summary>
  ///
  /// </summary>
  /// <param name="config"></param>
  /// <returns></returns>
  bool initialize(const QCefConfig* config);

  /// <summary>
  ///
  /// </summary>
  /// <returns></returns>
  const QCefConfig* cefConfig() const;

  /// <summary>
  /// Adds a url mapping item with local web resource directory
  /// </summary>
  /// <param name="path">The path to the local resource directory</param>
  /// <param name="url">The url to be mapped to</param>
  /// <param name="priority">The priority</param>
  void addLocalFolderResource(const QString& path, const QString& url, int priority = 0);

  /// <summary>
  /// Adds a url mapping item with local archive (.zip) file which contains the web resource
  /// </summary>
  /// <param name="path">The path to the local archive file</param>
  /// <param name="url">The url to be mapped to</param>
  /// <param name="password">The password of the archive</param>
  /// <param name="priority">The priority</param>
  void addArchiveResource(const QString& path, const QString& url, const QString& password = "", int priority = 0);

  /// <summary>
  ///
  /// </summary>
  /// <param name="name"></param>
  /// <param name="value"></param>
  /// <param name="domain"></param>
  /// <param name="url"></param>
  /// <returns></returns>
  bool addGlobalCookie(const std::string& name,
                       const std::string& value,
                       const std::string& domain,
                       const std::string& url);

  /// <summary>
  ///
  /// </summary>
  bool deleteAllCookies();

  /// <summary>
  ///
  /// </summary>
  /// <param name="sourceOrigin"></param>
  /// <param name="targetSchema"></param>
  /// <param name="targetDomain"></param>
  /// <param name="allowTargetSubdomains"></param>
  bool addCrossOriginWhitelistEntry(const QString& sourceOrigin,
                                    const QString& targetSchema,
                                    const QString& targetDomain,
                                    bool allowTargetSubdomains);

  /// <summary>
  ///
  /// </summary>
  /// <param name="sourceOrigin"></param>
  /// <param name="targetSchema"></param>
  /// <param name="targetDomain"></param>
  /// <param name="allowTargetSubdomains"></param>
  bool removeCrossOriginWhitelistEntry(const QString& sourceOrigin,
                                       const QString& targetSchema,
                                       const QString& targetDomain,
                                       bool allowTargetSubdomains);

  /// <summary>
  ///
  /// </summary>
  bool clearCrossOriginWhitelistEntry();

  /// <summary>
  ///
  /// </summary>
  void uninitialize();

  /// <summary>
  ///
  /// </summary>
  /// <param name="delayMs"></param>
  void scheduleCefLoopWork(int64_t delayMs);

public slots:
  /// <summary>
  ///
  /// </summary>
  void onAboutToQuit();

  /// <summary>
  ///
  /// </summary>
  void performCefLoopWork();

protected:
  /// <summary>
  ///
  /// </summary>
  /// <param name="argc"></param>
  /// <param name="argv"></param>
  /// <param name="config"></param>
  /// <returns></returns>
  bool initializeCef(const QCefConfig* config);

  /// <summary>
  ///
  /// </summary>
  void uninitializeCef();
};
