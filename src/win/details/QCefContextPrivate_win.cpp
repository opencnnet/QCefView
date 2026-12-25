#include "../../details/QCefContextPrivate.h"

#define NO_SHLWAPI_ISOS
#include <Shlwapi.h>
#undef NO_SHLWAPI_ISOS

#include <QDebug>
#include <QDir>

#include <CefViewCoreProtocol.h>

#include "../../details/QCefConfigPrivate.h"

/// <summary>
/// The subdirectory of the application binary directory which holds the CEF
/// runtime files (libcef.dll, the helper process and the CEF resources), empty
/// when the CEF runtime is deployed directly next to the application binaries.
/// </summary>
/// <remarks>
/// The layout is chosen at build time, see CEF_RUNTIME_IN_SUBDIR in the top
/// level CMakeLists.txt. This value must match the layout which the build system
/// deployed, otherwise libcef.dll can not be loaded.
/// </remarks>
#ifndef QCEFVIEW_CEF_RUNTIME_SUBDIR
#define QCEFVIEW_CEF_RUNTIME_SUBDIR "CefView"
#endif

namespace {
/// <summary>
/// Windows 10 Threshold 1 (build 10240) is the oldest Windows build supported
/// by Chromium 110 and later. Newer Chromium releases may need more Windows
/// APIs than such an old build provides; those cases are caught by the loader
/// probe and the exact build is reported in the initialization diagnostics.
/// </summary>
constexpr DWORD kMinimumSupportedWindowsBuild = 10240;

/// <summary>
/// The layout of RTL_OSVERSIONINFOW, declared locally to avoid including
/// winternl.h which conflicts with a number of other Windows headers.
/// </summary>
struct OsVersionInfo
{
  ULONG dwOSVersionInfoSize;
  ULONG dwMajorVersion;
  ULONG dwMinorVersion;
  ULONG dwBuildNumber;
  ULONG dwPlatformId;
  WCHAR szCSDVersion[128];
};

/// <summary>
/// Reads the real Windows version. RtlGetVersion is used instead of
/// GetVersionEx/VersionHelpers because those are affected by the "supportedOS"
/// entries of the application manifest and may report a wrong version.
/// </summary>
/// <param name="osvi">Receives the version information on success</param>
/// <returns>True if the version was read; otherwise false</returns>
bool
queryOperatingSystemVersion(OsVersionInfo& osvi)
{
  using RtlGetVersionFn = LONG(WINAPI*)(OsVersionInfo*);

  auto ntdll = ::GetModuleHandleW(L"ntdll.dll");
  if (!ntdll)
    return false;

  auto rtlGetVersion = reinterpret_cast<RtlGetVersionFn>(::GetProcAddress(ntdll, "RtlGetVersion"));
  if (!rtlGetVersion)
    return false;

  osvi.dwOSVersionInfoSize = sizeof(osvi);
  if (rtlGetVersion(&osvi) != 0) // STATUS_SUCCESS
    return false;

  return true;
}

/// <summary>
/// Formats the Windows version as major.minor.build for logs and diagnostics.
/// </summary>
QString
formatOperatingSystemVersion(const OsVersionInfo& osvi)
{
  return QStringLiteral("%1.%2.%3")
    .arg(osvi.dwMajorVersion)
    .arg(osvi.dwMinorVersion)
    .arg(osvi.dwBuildNumber);
}

/// <summary>
/// Checks whether the current Windows build is able to run the bundled CEF
/// runtime. Chromium 110 dropped Windows 7, Windows 8 and Windows 8.1, so
/// Windows 10 build 10240 is the lower bound. If the version could not be
/// determined the load probe decides instead.
/// </summary>
bool
isOperatingSystemSupported(const OsVersionInfo& osvi)
{
  // Windows 7 = 6.1, Windows 8 = 6.2, Windows 8.1 = 6.3, Windows 10/11 = 10.0
  if (osvi.dwMajorVersion > 10)
    return true;
  if (osvi.dwMajorVersion < 10)
    return false;
  return osvi.dwBuildNumber >= kMinimumSupportedWindowsBuild;
}

/// <summary>
/// Gets the system description of a Win32 error code without throwing.
/// </summary>
QString
formatWindowsErrorMessage(DWORD errorCode)
{
  if (errorCode == 0)
    return QString();

  LPWSTR buffer = nullptr;
  const DWORD length = ::FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                                        nullptr,
                                        errorCode,
                                        MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
                                        reinterpret_cast<LPWSTR>(&buffer),
                                        0,
                                        nullptr);

  QString message;
  if (length > 0 && buffer)
    message = QString::fromWCharArray(buffer, static_cast<int>(length));
  if (buffer)
    ::LocalFree(buffer);

  message.replace(QStringLiteral("\r"), QStringLiteral(" "));
  message.replace(QStringLiteral("\n"), QStringLiteral(" "));
  return message.trimmed();
}

/// <summary>
/// Probes whether the CEF runtime can be loaded in the current process.
/// </summary>
/// <param name="libCefPath">The full path of libcef.dll</param>
/// <param name="lastError">Receives GetLastError() when the probe fails</param>
/// <returns>True if the CEF runtime could be loaded; otherwise false</returns>
/// <remarks>
/// Because QCefView delay-loads libcef.dll, a failed load would otherwise raise
/// a structured exception which terminates the process instead of returning an
/// error. Loading it explicitly here turns that into an ordinary failure.
///
/// The module is intentionally kept loaded, the delay-loaded imports will
/// resolve to this very module.
/// </remarks>
bool
probeCefRuntime(const std::wstring& libCefPath, DWORD& lastError)
{
  lastError = 0;

  // Suppress the loader's hard error message box. Without this a failed load
  // pops up a modal dialog naming the missing entry point before LoadLibraryExW
  // ever returns NULL.
  DWORD previousErrorMode = 0;
  ::SetThreadErrorMode(SEM_FAILCRITICALERRORS, &previousErrorMode);

  HMODULE handle = ::LoadLibraryExW(libCefPath.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);

  if (!handle) {
    // Keep the suppressed error mode, a later load attempt must not be able to
    // bring up the loader's hard error dialog either.
    lastError = ::GetLastError();
    return false;
  }

  ::SetThreadErrorMode(previousErrorMode, nullptr);

  return true;
}
} // namespace

bool
QCefContextPrivate::initializeCef(const QCefConfig* config)
{
  auto& diagnostics = cefInitializationDiagnostics_;

  OsVersionInfo osvi = {};
  const bool osVersionKnown = queryOperatingSystemVersion(osvi);
  diagnostics.osVersion = osVersionKnown ? formatOperatingSystemVersion(osvi) : QStringLiteral("unknown");

  std::vector<wchar_t> modPath(MAX_PATH * 4);
  const DWORD modulePathLength = ::GetModuleFileNameW(nullptr, modPath.data(), static_cast<DWORD>(modPath.size()));
  if (modulePathLength == 0 || modulePathLength >= modPath.size()) {
    DWORD errorCode = ::GetLastError();
    if (errorCode == 0)
      errorCode = ERROR_INSUFFICIENT_BUFFER;
    diagnostics.error = QCefContext::InitializationError::RuntimeLoadFailed;
    diagnostics.failedStage = QCefContext::InitializationStage::RuntimePathResolution;
    diagnostics.win32ErrorCode = static_cast<quint32>(errorCode);
    diagnostics.win32ErrorMessage = formatWindowsErrorMessage(errorCode);
    return false;
  }

  if (!::PathRemoveFileSpecW(modPath.data())) {
    DWORD errorCode = ::GetLastError();
    if (errorCode == 0)
      errorCode = ERROR_BAD_PATHNAME;
    diagnostics.error = QCefContext::InitializationError::RuntimeLoadFailed;
    diagnostics.failedStage = QCefContext::InitializationStage::RuntimePathResolution;
    diagnostics.win32ErrorCode = static_cast<quint32>(errorCode);
    diagnostics.win32ErrorMessage = formatWindowsErrorMessage(errorCode);
    return false;
  }

  // The CEF runtime files are either deployed next to the application binaries
  // or into a subdirectory of it, see CEF_RUNTIME_IN_SUBDIR. Append the
  // subdirectory so that everything below works on the directory which actually
  // contains libcef.dll.
  const std::wstring cefRuntimeSubDir = QString::fromUtf8(QCEFVIEW_CEF_RUNTIME_SUBDIR).toStdWString();
  if (!cefRuntimeSubDir.empty() && !::PathCombineW(modPath.data(), modPath.data(), cefRuntimeSubDir.c_str())) {
    diagnostics.error = QCefContext::InitializationError::RuntimeLoadFailed;
    diagnostics.failedStage = QCefContext::InitializationStage::RuntimePathResolution;
    diagnostics.win32ErrorCode = static_cast<quint32>(ERROR_INVALID_PARAMETER);
    diagnostics.win32ErrorMessage = formatWindowsErrorMessage(ERROR_INVALID_PARAMETER);
    return false;
  }

  diagnostics.runtimeDirectory = QString::fromWCharArray(modPath.data());

  const std::wstring libCefPath = std::wstring(modPath.data()) + L"\\libcef.dll";
  diagnostics.libCefPath = QString::fromStdWString(libCefPath);

  // Refuse to continue on systems which can not run the bundled CEF runtime.
  // This has to happen before libcef.dll is touched at all.
  //
  // CEF is based on Chromium 110 or later, which dropped support for Windows 7,
  // Windows 8 and Windows 8.1. Checking this before anything else is essential:
  // when the loader is asked to map libcef.dll on those systems it reports the
  // missing entry point in a modal hard error dialog (for example "The procedure
  // entry point DiscardVirtualMemory could not be located in the dynamic link
  // library KERNEL32.dll"), and that dialog is shown even though the failed load
  // itself is handled by the caller.
  if (osVersionKnown && !isOperatingSystemSupported(osvi)) {
    diagnostics.error = QCefContext::InitializationError::OperatingSystemUnsupported;
    diagnostics.failedStage = QCefContext::InitializationStage::OperatingSystemCheck;
    return false;
  }

  ::SetDllDirectoryW(modPath.data());

  // Probe the CEF runtime before touching any CEF API. The version check above
  // only covers the systems we know about, this covers everything else. A
  // delay-load failure would terminate the process instead of reporting the
  // failure.
  DWORD loadError = 0;
  if (!probeCefRuntime(libCefPath, loadError)) {
    diagnostics.error = QCefContext::InitializationError::RuntimeLoadFailed;
    diagnostics.failedStage = QCefContext::InitializationStage::RuntimeProbe;
    diagnostics.win32ErrorCode = static_cast<quint32>(loadError);
    diagnostics.win32ErrorMessage = formatWindowsErrorMessage(loadError);
    return false;
  }

#if CEF_VERSION_MAJOR < 112
  // Enable High-DPI support on Windows 7 or newer.
  CefEnableHighDPISupport();
#endif

  // Build CefSettings
  CefSettings cef_settings;
  QCefConfigPrivate::CopyToCefSettings(config, &cef_settings);

#if CEF_VERSION_MAJOR >= 125 && CEF_VERSION_MAJOR <= 127
  //  https://github.com/chromiumembedded/cef/issues/3685
  cef_settings.chrome_runtime = true;
#endif

  // fixed values
#if CEF_VERSION_MAJOR < 128
  cef_settings.pack_loading_disabled = false;
#endif

  // external message pump
  if (cef_settings.multi_threaded_message_loop) {
    cef_settings.external_message_pump = false;
  } else {
    cef_settings.external_message_pump = true;
  }

  // path values
  if (CefString(&cef_settings.browser_subprocess_path).empty()) {
    QString strExePath = QDir(QString::fromWCharArray(modPath.data())).filePath(kCefViewRenderProcessName);
    CefString(&cef_settings.browser_subprocess_path) = QDir::toNativeSeparators(strExePath).toStdString();
  }

  // create job object
  DWORD dwProcessId = ::GetProcessId(::GetCurrentProcess());
  windowsJobName_ = QString("CefView-Job-{f0a3c1e3-ff89-4581-8a45-f0bfd74c4bb0}-%1").arg(dwProcessId);
  windowsJobHandle_ = ::CreateJobObjectA(nullptr, windowsJobName_.toStdString().c_str());
  if (nullptr == windowsJobHandle_) {
    qWarning() << "Failed to create windows job object:" << ::GetLastError();
  } else {
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION info;
    ::memset(&info, 0, sizeof(info));
    info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK;
    if (!::SetInformationJobObject(windowsJobHandle_, JobObjectExtendedLimitInformation, &info, sizeof(info))) {
      qWarning() << "Failed to set information for windows job object:" << GetLastError();
    }
  }

  // Initialize CEF
  auto cmdArgs = QCefConfigPrivate::GetCommandLineArgs(config);
  cmdArgs[kCefViewWindowsJobNameKey] = windowsJobName_.toStdString();
  auto appDelegate = std::make_shared<CCefAppDelegate>(this, cmdArgs);
  auto builtinSchemeName = config ? config->builtinSchemeName().toStdString() : std::string();
  auto bridgeObjectName = config ? config->bridgeObjectName().toStdString() : std::string();
  auto app = new CefViewBrowserApp(builtinSchemeName, bridgeObjectName, appDelegate);

  void* sandboxInfo = nullptr;
#if defined(CEF_USE_SANDBOX)
  // Manage the life span of the sandbox information object. This is necessary
  // for sandbox support on Windows. See cef_sandbox_win.h for complete details.
  static CefScopedSandboxInfo scopedSandbox;
  sandboxInfo = scopedSandbox.sandbox_info();
#endif

  CefMainArgs main_args(::GetModuleHandle(nullptr));
  if (!CefInitialize(main_args, cef_settings, app, sandboxInfo)) {
    diagnostics.error = QCefContext::InitializationError::RuntimeInitializationFailed;
    diagnostics.failedStage = QCefContext::InitializationStage::RuntimeInitialization;
    return false;
  }

  pApp_ = app;
  pAppDelegate_ = appDelegate;

  return true;
}

void
QCefContextPrivate::uninitializeCef()
{
  if (!pApp_)
    return;

  pAppDelegate_ = nullptr;
  pApp_ = nullptr;

  // shutdown the cef
  CefShutdown();

  // clean job object
  if (windowsJobHandle_) {
    ::CloseHandle(windowsJobHandle_);
    windowsJobHandle_ = nullptr;
  }
}
