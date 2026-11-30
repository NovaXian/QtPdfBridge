#include "pdfpreviewwidget.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLabel>
#include <QStringList>
#include <QUrl>
#include <QVBoxLayout>
#include <QWindow>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace {

QString previewProgramPath()
{
    const QDir appDir(QCoreApplication::applicationDirPath());
#if defined(Q_OS_WIN) && defined(Q_PROCESSOR_X86_64)
    return appDir.filePath(QStringLiteral("Libs/pdfView/win-x64-single/PreView.exe"));
#elif defined(Q_OS_LINUX) && defined(Q_PROCESSOR_X86_64)
    return appDir.filePath(QStringLiteral("Libs/pdfView/linux-x64-single/PreView"));
#elif defined(Q_OS_LINUX) && defined(Q_PROCESSOR_ARM_64)
    return appDir.filePath(QStringLiteral("Libs/pdfView/linux-arm64-single/PreView"));
#else
    return {};
#endif
}

#ifdef Q_OS_WIN

struct WindowSearch
{
    DWORD processId;
    HWND window = nullptr;
};

BOOL CALLBACK findTopLevelWindow(HWND window, LPARAM context)
{
    auto *search = reinterpret_cast<WindowSearch *>(context);
    DWORD processId = 0;
    GetWindowThreadProcessId(window, &processId);
    if (processId != search->processId || !IsWindowVisible(window) || GetWindow(window, GW_OWNER))
        return TRUE;

    search->window = window;
    return FALSE;
}

class WindowsPreviewHost final : public QWidget
{
public:
    explicit WindowsPreviewHost(QWidget *parent) : QWidget(parent)
    {
        setAttribute(Qt::WA_DontCreateNativeAncestors);
        setAttribute(Qt::WA_NativeWindow);
    }

    bool attach(HWND window)
    {
        const auto parentWindow = reinterpret_cast<HWND>(winId());
        // SetParent does not update the Win32 style bits when changing window roles.
        const auto originalStyle = GetWindowLongPtr(window, GWL_STYLE);
        const auto frame = WS_POPUP | WS_CAPTION | WS_THICKFRAME | WS_SYSMENU
                         | WS_MINIMIZEBOX | WS_MAXIMIZEBOX;
        SetWindowLongPtr(window, GWL_STYLE, (originalStyle & ~frame) | WS_CHILD);
        SetParent(window, parentWindow);
        if (GetParent(window) != parentWindow) {
            SetWindowLongPtr(window, GWL_STYLE, originalStyle);
            return false;
        }

        m_window = window;
        resizePreview(SWP_FRAMECHANGED);
        return true;
    }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QWidget::resizeEvent(event);
        resizePreview(0);
    }

private:
    void resizePreview(UINT flags)
    {
        // GetClientRect gives the size in native pixels, including on scaled displays.
        RECT rect;
        if (m_window && GetClientRect(reinterpret_cast<HWND>(winId()), &rect)) {
            SetWindowPos(m_window, nullptr, 0, 0, rect.right, rect.bottom,
                         flags | SWP_NOACTIVATE | SWP_NOZORDER | SWP_ASYNCWINDOWPOS);
        }
    }

    HWND m_window = nullptr;
};

#endif

} // namespace

PdfPreviewWidget::PdfPreviewWidget(QWidget *parent)
    : QWidget(parent)
    , m_placeholder(new QLabel(tr("请选择要预览的 PDF。"), this))
    , m_layout(new QVBoxLayout(this))
{
    m_placeholder->setAlignment(Qt::AlignCenter);
    m_placeholder->setWordWrap(true);
    m_placeholder->setTextFormat(Qt::PlainText);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->addWidget(m_placeholder, 1);

    m_windowPoll.setInterval(100);
    m_startTimeout.setSingleShot(true);
    m_stopTimeout.setSingleShot(true);
    connect(&m_windowPoll, &QTimer::timeout, this, &PdfPreviewWidget::findWindowsPreview);
    connect(&m_stopTimeout, &QTimer::timeout, &m_process, &QProcess::kill);
    connect(&m_startTimeout, &QTimer::timeout, this, [this] {
        m_startError = tr("等待预览窗口超时。");
        requestStop();
    });

    connect(&m_process, &QProcess::readyReadStandardOutput, this, &PdfPreviewWidget::readPreviewOutput);
    connect(&m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &PdfPreviewWidget::processFinished);
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            if (!m_stopping)
                m_startError = tr("启动预览程序失败。%1").arg(m_process.errorString());
            processFinished(-1, QProcess::NormalExit);
        }
    });
}

PdfPreviewWidget::~PdfPreviewWidget()
{
    m_process.disconnect(this);
    if (m_process.state() != QProcess::NotRunning) {
        askProcessToExit();
        if (!m_process.waitForFinished(600)) {
            m_process.kill();
            m_process.waitForFinished(1000);
        }
    }
    delete m_container;
}

void PdfPreviewWidget::openPdf(const QString &pdfPath)
{
    const QFileInfo file(pdfPath);
    if (!file.isFile() || !file.isReadable()) {
        showStatus(tr("无法读取 PDF：%1").arg(QDir::toNativeSeparators(pdfPath)));
        return;
    }

    const QString absolutePath = file.absoluteFilePath();
    if (m_process.state() != QProcess::NotRunning) {
        // Keep the newest request while the previous viewer is shutting down.
        m_pendingPdfPath = absolutePath;
        requestStop();
        return;
    }

    startPreview(absolutePath);
}

void PdfPreviewWidget::startPreview(const QString &pdfPath)
{
    const QString programPath = previewProgramPath();
    if (programPath.isEmpty()) {
        openWithSystemViewer(pdfPath, tr("当前平台没有对应的预览程序。"));
        return;
    }

    const QFileInfo program(programPath);
    if (!program.isFile() || !program.isExecutable()) {
        openWithSystemViewer(pdfPath, tr("找不到预览程序或缺少执行权限：%1")
                                         .arg(QDir::toNativeSeparators(programPath)));
        return;
    }

    QStringList arguments{pdfPath};
#ifdef Q_OS_LINUX
    if (QGuiApplication::platformName() != QStringLiteral("xcb")) {
        openWithSystemViewer(pdfPath, tr("内嵌预览需要 Qt 的 xcb 平台插件。"));
        return;
    }
    // Linux PreView writes PREVIEW_WINDOW <XID> and watches the host's stdin pipe.
    arguments << QStringLiteral("--qt-embed");
#endif
    m_pdfPath = pdfPath;
    m_process.setWorkingDirectory(program.absolutePath());
    showStatus(tr("正在启动 PDF 预览…"));
    m_startTimeout.start(20000);
#ifdef Q_OS_WIN
    m_windowPoll.start();
#endif
    m_process.start(program.absoluteFilePath(), arguments);
}

void PdfPreviewWidget::readPreviewOutput()
{
#ifdef Q_OS_LINUX
    const QByteArray prefix("PREVIEW_WINDOW ");
    while (m_process.canReadLine()) {
        const QByteArray line = m_process.readLine().trimmed();
        if (m_stopping || m_container || !line.startsWith(prefix))
            continue;

        bool ok = false;
        const qulonglong id = line.mid(prefix.size()).toULongLong(&ok);
        if (ok && id > 0 && id <= 0xffffffffULL)
            embedWindow(static_cast<WId>(id));
    }
#else
    m_process.readAllStandardOutput();
#endif
}

void PdfPreviewWidget::findWindowsPreview()
{
#ifdef Q_OS_WIN
    if (m_process.state() != QProcess::Running)
        return;

    WindowSearch search;
    search.processId = static_cast<DWORD>(m_process.processId());
    EnumWindows(findTopLevelWindow, reinterpret_cast<LPARAM>(&search));
    if (search.window)
        embedWindow(reinterpret_cast<WId>(search.window));
#endif
}

void PdfPreviewWidget::embedWindow(WId windowId)
{
    m_windowId = windowId;
#ifdef Q_OS_WIN
    auto *host = new WindowsPreviewHost(this);
    m_container = host;
#else
    QWindow *foreignWindow = QWindow::fromWinId(windowId);
    if (!foreignWindow) {
        m_startError = tr("Qt 无法接管预览窗口句柄。");
        requestStop();
        return;
    }
    m_container = QWidget::createWindowContainer(foreignWindow, this);
    m_container->setFocusPolicy(Qt::StrongFocus);
#endif

    m_layout->addWidget(m_container, 1);
    m_placeholder->hide();
    m_container->show();
#ifdef Q_OS_WIN
    if (!host->attach(reinterpret_cast<HWND>(windowId))) {
        m_startError = tr("Windows 无法嵌入预览窗口。");
        requestStop();
        return;
    }
#endif
    m_windowPoll.stop();
    m_startTimeout.stop();
    showStatus(tr("预览窗口已打开。"));
}

void PdfPreviewWidget::closePreview()
{
    m_pendingPdfPath.clear();
    m_startError.clear();
    requestStop();
}

void PdfPreviewWidget::requestStop()
{
    if (m_stopping || m_process.state() == QProcess::NotRunning)
        return;

    m_stopping = true;
    m_windowPoll.stop();
    m_startTimeout.stop();
    m_stopTimeout.start(3000);
    showStatus(tr("正在关闭预览…"));
    askProcessToExit();
}

void PdfPreviewWidget::askProcessToExit()
{
#ifdef Q_OS_WIN
    // The embedded HWND is a child window, so close it directly.
    if (!m_windowId || !PostMessage(reinterpret_cast<HWND>(m_windowId), WM_CLOSE, 0, 0))
        m_process.terminate();
#else
    m_process.closeWriteChannel();
#endif
}

void PdfPreviewWidget::processFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    m_windowPoll.stop();
    m_startTimeout.stop();
    m_stopTimeout.stop();

    const bool windowWasEmbedded = m_container != nullptr;
    delete m_container;
    m_container = nullptr;
    m_windowId = 0;
    m_placeholder->show();

    const QString diagnostics = QString::fromUtf8(m_process.readAllStandardError()).trimmed();
    const QString pdfPath = m_pdfPath;
    const QString nextPdfPath = m_pendingPdfPath;
    QString startError = m_startError;
    const bool stoppedByHost = m_stopping;
    m_pdfPath.clear();
    m_pendingPdfPath.clear();
    m_startError.clear();
    m_stopping = false;

    if (!nextPdfPath.isEmpty()) {
        openPdf(nextPdfPath);
        return;
    }

    if (startError.isEmpty() && !windowWasEmbedded && !stoppedByHost)
        startError = tr("预览程序在打开窗口前退出（退出码 %1）。").arg(exitCode);

    if (!startError.isEmpty()) {
        openWithSystemViewer(pdfPath, (startError + QLatin1Char(' ') + diagnostics.left(350)).trimmed());
    } else if (!stoppedByHost && (exitStatus == QProcess::CrashExit || exitCode != 0)) {
        showStatus(tr("预览程序异常退出（退出码 %1）。%2").arg(exitCode).arg(diagnostics.left(350)));
    } else {
        showStatus(tr("预览已关闭。"));
    }
}

void PdfPreviewWidget::openWithSystemViewer(const QString &pdfPath, const QString &reason)
{
    const bool opened = QDesktopServices::openUrl(QUrl::fromLocalFile(pdfPath));
    const QString result = opened ? tr("已请求系统默认程序打开 PDF。")
                                  : tr("系统默认程序也无法打开 PDF。");
    showStatus(reason + QLatin1Char('\n') + result);
}

void PdfPreviewWidget::showStatus(const QString &message)
{
    m_placeholder->setText(message);
    QString statusBarMessage = message;
    statusBarMessage.replace(QLatin1Char('\n'), QLatin1Char(' '));
    emit statusChanged(statusBarMessage);
}
