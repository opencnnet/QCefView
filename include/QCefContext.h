/*
 * File: QCefContext.h
 * Project: QCefView
 * Created: 29th March 2016
 * Author: Sheen
 * Source: https://github.com/cefview/qcefview
 * Docs: https://cefview.github.io/QCefView/
 */
#ifndef QCEFCONTEXT_H
#define QCEFCONTEXT_H
#pragma once
#include <QCefView_global.h>

#pragma region qt_headers
#include <QCoreApplication>
#include <QScopedPointer>
#include <QString>
#pragma endregion

#include <QCefConfig.h>

class QCefContextPrivate;

/// <summary>
/// Represents the CEF context
/// </summary>
class QCEFVIEW_EXPORT QCefContext : public QObject
{
  Q_OBJECT
  Q_DECLARE_PRIVATE(QCefContext)
  QScopedPointer<QCefContextPrivate> d_ptr;

  friend class QCefView;

public:
  /// <summary>
  /// Describes why the CEF runtime is not available
  /// </summary>
  enum class InitializationError
  {
    /// <summary>
    /// The CEF runtime is available, no error occurred
    /// </summary>
    None = 0,

    /// <summary>
    /// The operating system is too old to run the bundled CEF runtime
    /// </summary>
    OperatingSystemUnsupported,

    /// <summary>
    /// The CEF binaries (for example libcef.dll) could not be loaded
    /// </summary>
    RuntimeLoadFailed,

    /// <summary>
    /// The CEF binaries were loaded but the CEF runtime failed to initialize
    /// </summary>
    RuntimeInitializationFailed,
  };
  Q_ENUM(InitializationError)

  /// <summary>
  /// Describes the stage at which the CEF initialization failed
  /// </summary>
  enum class InitializationStage
  {
    /// <summary>
    /// The CEF runtime is available, no stage failed
    /// </summary>
    None = 0,

    /// <summary>
    /// The Windows version check rejected the current system
    /// </summary>
    OperatingSystemCheck,

    /// <summary>
    /// The application directory or the libcef.dll path could not be resolved
    /// </summary>
    RuntimePathResolution,

    /// <summary>
    /// The libcef.dll load probe failed
    /// </summary>
    RuntimeProbe,

    /// <summary>
    /// libcef.dll was loaded but CefInitialize() failed
    /// </summary>
    RuntimeInitialization,
  };
  Q_ENUM(InitializationStage)

  /// <summary>
  /// Structured diagnostics for the last CEF initialization attempt
  /// </summary>
  /// <remarks>
  /// Unlike the Qt warnings emitted while initializing CEF, this information
  /// can be read by the host application after constructing the context and
  /// written to its own business log. The fields are populated on every
  /// platform, platform specific fields stay empty where they do not apply.
  /// </remarks>
  struct InitializationDiagnostics
  {
    /// <summary>
    /// The high level initialization error, None when CEF is available
    /// </summary>
    InitializationError error = InitializationError::None;

    /// <summary>
    /// The stage which failed, None when CEF is available
    /// </summary>
    InitializationStage failedStage = InitializationStage::None;

    /// <summary>
    /// The directory which was searched for the CEF runtime
    /// </summary>
    QString runtimeDirectory;

    /// <summary>
    /// The full path of libcef.dll which was passed to the loader probe.
    /// This is filled on Windows even when the operating system check fails.
    /// </summary>
    QString libCefPath;

    /// <summary>
    /// The GetLastError() value which caused a Windows runtime load probe to
    /// fail, zero when the error is not applicable
    /// </summary>
    quint32 win32ErrorCode = 0;

    /// <summary>
    /// The system description of win32ErrorCode, empty when not available
    /// </summary>
    QString win32ErrorMessage;

    /// <summary>
    /// The current Windows version in major.minor.build form, empty when the
    /// platform does not report it
    /// </summary>
    QString osVersion;

    /// <summary>
    /// The short human-readable summary of the failure. For a runtime load or
    /// initialization failure, the QCefView placeholder displays the complete
    /// cefInitializationDiagnosticsString(), which includes this summary.
    /// </summary>
    QString message;
  };

  /// <summary>
  /// Constructs the CEF context
  /// </summary>
  /// <param name="app">The application</param>
  /// <param name="argc">The argument count</param>
  /// <param name="argv">The argument list pointer</param>
  /// <param name="config">The <see cref="QCefConfig"/> instance</param>
  QCefContext(QCoreApplication* app, int argc, char** argv, const QCefConfig* config);

  /// <summary>
  /// Gets the unique default instance
  /// </summary>
  /// <returns>The default instance</returns>
  static QCefContext* instance();

  /// <summary>
  /// Destructs the CEF context
  /// </summary>
  ~QCefContext();

  /// <summary>
  /// Adds a url mapping item with local web resource directory. This works for all QCefView instances
  /// created subsequently
  /// </summary>
  /// <param name="path">The path to the local resource directory</param>
  /// <param name="url">The url to be mapped to</param>
  /// <param name="priority">The priority</param>
  void addLocalFolderResource(const QString& path, const QString& url, int priority = 0);

  /// <summary>
  /// Adds a url mapping item with local archive (.zip) file which contains the web resource. 
  /// This works for all QCefView instances created subsequently
  /// </summary>
  /// <param name="path">The path to the local archive file</param>
  /// <param name="url">The url to be mapped to</param>
  /// <param name="password">The password of the archive</param>
  /// <param name="priority">The priority</param>
  void addArchiveResource(const QString& path, const QString& url, const QString& password = "", int priority = 0);

  /// <summary>
  /// Adds a cookie to the CEF context, this cookie is accessible from all browsers created with this context
  /// </summary>
  /// <param name="name">The cookie item name</param>
  /// <param name="value">The cookie item value</param>
  /// <param name="domain">The applicable domain name</param>
  /// <param name="url">The applicable url</param>
  /// <returns>True on success; otherwise false</returns>
  bool addCookie(const QString& name, const QString& value, const QString& domain, const QString& url);

  /// <summary>
  /// Deletes all cookies from the CEF context
  /// </summary>
  /// <returns>True on success; otherwise false</returns>
  bool deleteAllCookies();

  /// <summary>
  /// Adds an entry to the cross-origin access whitelist. For details please refer to:
  /// https://github.com/chromiumembedded/cef/blob/605c2bac86415dcec1e2902cdc46dc11c1ad026a/include/cef_origin_whitelist.h#L81C23-L81C23
  /// </summary>
  /// <param name="sourceOrigin">The source origin</param>
  /// <param name="targetSchema">The target schema</param>
  /// <param name="targetDomain">The target domain</param>
  /// <param name="allowTargetSubdomains">Whether to allow subdomain or not</param>
  /// <returns>True on success; otherwise false</returns>
  bool addCrossOriginWhitelistEntry(const QString& sourceOrigin,
                                    const QString& targetSchema,
                                    const QString& targetDomain,
                                    bool allowTargetSubdomains);

  /// <summary>
  /// Removes an entry from the cross-origin access whitelist. For details please refer to:
  /// https://github.com/chromiumembedded/cef/blob/605c2bac86415dcec1e2902cdc46dc11c1ad026a/include/cef_origin_whitelist.h#L91C12-L91C12
  /// </summary>
  /// <param name="sourceOrigin">The source origin</param>
  /// <param name="targetSchema">The target schema</param>
  /// <param name="targetDomain">The target domain</param>
  /// <param name="allowTargetSubdomains">Whether to allow subdomain or not</param>
  /// <returns>True on success; otherwise false</returns>
  bool removeCrossOriginWhitelistEntry(const QString& sourceOrigin,
                                       const QString& targetSchema,
                                       const QString& targetDomain,
                                       bool allowTargetSubdomains);

  /// <summary>
  /// Removes all entries from the cross-origin access whitelist.
  /// </summary>
  bool clearCrossOriginWhitelistEntry();

  /// <summary>
  /// Gets the QCefConfig
  /// </summary>
  /// <returns>The QCefConfig instance</returns>
  const QCefConfig* cefConfig() const;

  /// <summary>
  /// Indicates whether the CEF runtime is available and has been initialized successfully
  /// </summary>
  /// <returns>True if CEF is available; otherwise false</returns>
  /// <remarks>
  /// This returns false when the CEF binaries can not be used on the current
  /// system, for example on Windows 7, Windows 8 and Windows 8.1 or when the
  /// CEF binaries can not be loaded. In that case the <see cref="QCefView"/>
  /// instances display a placeholder message instead of web content. The
  /// message set with <see cref="QCefConfig::setUnsupportedMessage"/> is shown
  /// for an unsupported operating system, any other failure shows a generic
  /// message
  /// </remarks>
  bool isCefAvailable() const;

  /// <summary>
  /// Gets the reason why the CEF runtime is not available
  /// </summary>
  /// <returns>
  /// The initialization error, <see cref="InitializationError::None"/> when the
  /// CEF runtime is available
  /// </returns>
  /// <remarks>
  /// This distinguishes the cases which <see cref="isCefAvailable"/> reports as
  /// false, for example an unsupported operating system, CEF binaries which can
  /// not be loaded, and a failed CefInitialize() call
  /// </remarks>
  InitializationError cefInitializationError() const;

  /// <summary>
  /// Gets structured diagnostics for the last CEF initialization attempt
  /// </summary>
  /// <returns>
  /// The diagnostics. error is None when the CEF runtime is available, while
  /// the runtime directory and libcef.dll paths are still populated.
  /// </returns>
  InitializationDiagnostics cefInitializationDiagnostics() const;

  /// <summary>
  /// Formats cefInitializationDiagnostics() as a single key=value log line
  /// </summary>
  /// <returns>
  /// The diagnostic fields including the error, failed stage, searched path,
  /// Win32 error code and message, Windows version and summary message.
  /// The same text is displayed by the QCefView placeholder for runtime load
  /// and initialization failures.
  /// </returns>
  /// <remarks>
  /// This is intended to be passed to the host application's own logger, for
  /// example: qWarning().noquote() &lt;&lt; context-&gt;cefInitializationDiagnosticsString();
  /// </remarks>
  QString cefInitializationDiagnosticsString() const;

protected:
  /// <summary>
  /// Initialize the CEF context
  /// </summary>
  /// <param name="config">The <see cref="QCefConfig"/> instance</param>
  /// <returns>True on success; otherwise false</returns>
  bool init(const QCefConfig* config);

  /// <summary>
  /// Uninitialize the CEF context
  /// </summary>
  void uninit();

private:
  /// <summary>
  /// The default instance
  /// </summary>
  static QCefContext* s_self;
};

#endif // QCEFCONTEXT_H
