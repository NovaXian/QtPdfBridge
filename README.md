# Qt Embedded PDF Viewer Example

Open a local PDF file inside the Qt Widgets `ViewPage`. Qt detects the operating system and target architecture, then launches the Avalonia viewer under `Libs/pdfView` and embeds its window in the current page. PDF scrolling, `Ctrl` + mouse-wheel zooming, and printing are handled by `PreView`.

## Supported Platforms

| Qt Target Platform | Viewer Path Relative to the Qt Executable | Embedding Method |
| --- | --- | --- |
| Windows x64 | `Libs/pdfView/win-x64-single/PreView.exe` | Finds the viewer window `HWND` by process ID and embeds it in the Qt widget using Win32 `SetParent`. |
| Linux x64 (`x86_64`) | `Libs/pdfView/linux-x64-single/PreView` | Reads the X11 window ID output by the viewer and embeds the window in a Qt container. |
| Linux ARM64 (`aarch64`) | `Libs/pdfView/linux-arm64-single/PreView` | Uses the same X11 integration code as Linux x64, with an ARM64 build of the viewer. |

On Linux, embedding requires Qt to run with the `xcb` platform plugin. In a Wayland desktop session, XWayland can be used when it is enabled and `DISPLAY` is set; launch the application with `QT_QPA_PLATFORM=xcb`. This example uses Qt's window container to host the native window. See the [Qt window container documentation](https://doc.qt.io/qt-6/qwidget.html#createWindowContainer).

## How to Call It from C++

### 1. Open a PDF at a Known Path from ViewPage

The **Open PDF** button in [viewpage.cpp](viewpage.cpp) is already connected to this entry point. After generating a certificate or an original record, you can also pass the generated file path directly to `ViewPage::openPdf()`.

```cpp
// Call this from a ViewPage member function. pdfPath can be the path
// of a certificate that has just been exported.
openPdf(pdfPath);

// Windows absolute path example. Forward slashes can be used in C++ strings.
openPdf(QStringLiteral("D:/PDF/Calibration_Certificate.pdf"));

// Linux x64 and ARM64 use the same calling convention.
openPdf(QStringLiteral("/home/user/PDF/Calibration_Certificate.pdf"));
```

`ViewPage::openPdf()` calls `ui->preview->openPdf(pdfPath)`. The path is passed as a separate process argument, so filenames containing spaces or non-ASCII characters do not need extra quotation marks in C++. If the file is generated on a background thread, call the preview method from the Qt GUI thread.

### 2. Automatically Open a Default PDF at Startup

[main.cpp](main.cpp) includes an example that opens a PDF automatically. Place `preview.pdf` next to `pdfViewQT.exe` or the `pdfViewQT` executable. The PDF opens when the application starts, without requiring a button click.

```cpp
// Choose one of the following options in main.cpp.
const QString defaultPdfPath = QStringLiteral("preview.pdf");
// const QString defaultPdfPath = QStringLiteral("D:/PDF/Calibration_Certificate.pdf");
// const QString defaultPdfPath = QStringLiteral("/home/user/PDF/Calibration_Certificate.pdf");
// const QString defaultPdfPath = QString();
```

The default path can be absolute or relative to the **Qt executable directory**. If the default file exists, it opens automatically after the window is displayed. If the path is empty or the file does not exist, the page waits for the user to select a file.

You can override the default path at startup by passing a command-line argument. A relative command-line path is resolved against the **working directory** from which the application was launched.

```powershell
# Windows PowerShell
.\pdfViewQT.exe "D:\PDF\Calibration_Certificate.pdf"
```

```bash
# Linux x64 or ARM64
./pdfViewQT "/home/user/PDF/Calibration_Certificate.pdf"
```

### 3. Embed the Viewer in Your Own QWidget Page

Add [pdfpreviewwidget.h](pdfpreviewwidget.h) and [pdfpreviewwidget.cpp](pdfpreviewwidget.cpp) to your Qt Widgets project. For a Windows qmake project, add `win32: LIBS += -luser32`. Then add `PdfPreviewWidget` to the layout of an existing page.

```cpp
#include "pdfpreviewwidget.h"
#include <QVBoxLayout>

// ui->viewPage is the QWidget used to display the PDF in your application.
// If Qt Designer has already assigned a layout to the page, use
// ui->viewPage->layout() directly.
auto *layout = new QVBoxLayout(ui->viewPage);
auto *preview = new PdfPreviewWidget(ui->viewPage);
layout->addWidget(preview);

// Open a PDF using a local path obtained by your application logic.
preview->openPdf(pdfPath);

// Call this when returning to a list or switching to a page
// that does not need the PDF preview.
// preview->closePreview();
```

While the application is running, `openPdf()` closes the previous preview before opening a new file. `closePreview()` closes the viewer process asynchronously, and the process is also cleaned up when the widget is destroyed. If the viewer is missing, fails to start, or cannot be embedded in the current environment, the application asks the system's default PDF application to open the file through `QDesktopServices::openUrl(QUrl::fromLocalFile(...))`.

## Build and Run

A Qt Widgets desktop kit and qmake are required. Open `pdfViewQT.pro` in Qt Creator, select a kit for the target architecture, then build and run the project. If the runtime viewer files are already present, qmake copies the viewer for the current platform into the corresponding `Libs/pdfView` subdirectory under `bin/debug` or `bin/release`. If you add the viewer files afterward, run qmake again before building.

If you already have a published `PreView` package, extract it and place the corresponding executable in the source subdirectory listed in the table above. To build the viewer yourself, use `Libs/pdfView/src/PreView.csproj` with the .NET 8 SDK. The following `dotnet publish` commands produce self-contained, single-file applications. The target machine still needs the required system libraries. See the [.NET single-file deployment documentation](https://learn.microsoft.com/dotnet/core/deploying/single-file/overview).

Run all commands below from the directory containing `pdfViewQT.pro`.

### Window Embedding and Process Lifecycle by Platform

- **Windows x64:** `QProcess` starts `PreView.exe` asynchronously. Qt enumerates visible top-level windows by process ID. When the Qt container is resized, the child window size is updated in native pixels. When closing, Qt sends `WM_CLOSE` to the child window.
- **Linux x64 / ARM64:** The viewer is launched with `<PDF path> --qt-embed`. It writes a line in the format `PREVIEW_WINDOW <decimal XID>` to standard output. Qt then calls `QWindow::fromWinId()` and `QWidget::createWindowContainer()`. When closing, Qt closes the viewer's input pipe; the viewer exits after receiving EOF.
- Qt waits up to 20 seconds for the embedded window. If the process has not exited 3 seconds after a close request, Qt terminates it.

### Troubleshooting

| Symptom | What to Check |
| --- | --- |
| The PDF opens in the system viewer instead of being embedded | Check the reason shown in the status bar. Verify the `Libs/pdfView` directory next to the Qt application, execution permissions, and the Linux `xcb` plugin. |
| Linux reports `Permission denied` | Run `ls -l` on the `PreView` executable in both the build output directory and runtime directory. If necessary, run `chmod +x PreView`. |
| Linux reports `Exec format error` | Compare `uname -m` with the architecture reported by `file PreView`. ARM64 machines must use the executable from `linux-arm64-single`. |
| The viewer fails to start on Linux | Check the desktop session, `DISPLAY`, system libraries, and write permissions for the .NET single-file extraction directory. |
| No printers are found on Linux | Run `lpstat -e` to check whether CUPS can see any printers. |

## Screenshots

### Windows x64

<p align="center">
  <img src="images/win-x86.png" width="90%" alt="QtPdfBridge running on Windows x64">
</p>
