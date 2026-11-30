# Qt 内嵌 PDF 预览示例

在 Qt Widgets 的 `ViewPage` 中打开本地 PDF。Qt 根据操作系统和编译架构启动 `Libs/pdfView` 下的 Avalonia 预览器，把预览窗口嵌进当前页面。鼠标滚轮翻页、`Ctrl + 滚轮` 缩放和打印都由 `PreView` 处理。

## 支持的平台

| Qt 目标平台 | 相对于 Qt 可执行文件的预览器路径 | 内嵌方式 |
| --- | --- | --- |
| Windows x64 | `Libs/pdfView/win-x64-single/PreView.exe` | 根据进程 ID 查找 `HWND`，用 Win32 `SetParent` 放入 Qt 控件 |
| Linux x64（`x86_64`） | `Libs/pdfView/linux-x64-single/PreView` | 读取预览器输出的 X11 窗口 ID，用 Qt 容器嵌入 |
| Linux ARM64（`aarch64`） | `Libs/pdfView/linux-arm64-single/PreView` | 与 Linux x64 使用同一套 X11 代码，预览器使用 ARM64 编译版本 |

Linux 内嵌要求 Qt 运行在 `xcb` 上。在 Wayland 桌面中，已启用 XWayland 且 `DISPLAY` 有值时，可以用 `QT_QPA_PLATFORM=xcb` 启动。本示例使用 Qt 的窗口容器接管 Linux 原生窗口。 [Qt 窗口容器文档](https://doc.qt.io/qt-6/qwidget.html#createWindowContainer)

## 在 C++ 中怎么调用

### 1. 在 ViewPage 中打开已知路径

[viewpage.cpp](viewpage.cpp) 的“打开 PDF”按钮已经接好了这个入口。证书或原始记录生成完成后，也可以直接把生成路径传给 `ViewPage::openPdf()`。

```cpp
// ViewPage 的成员函数中，pdfPath 可以是刚导出的证书路径。
openPdf(pdfPath);

// Windows 绝对路径示例。C++ 字符串可以直接使用正斜杠。
openPdf(QStringLiteral("D:/PDF/检定证书.pdf"));

// Linux x64 和 ARM64 使用相同的调用方式。
openPdf(QStringLiteral("/home/user/PDF/检定证书.pdf"));
```

`ViewPage::openPdf()` 会调用 `ui->preview->openPdf(pdfPath)`。路径按单独的进程参数传递，含空格或中文的文件名无需在 C++ 中额外加引号。从后台线程生成文件时，请在 Qt 界面线程中调用预览。

### 2. 启动后自动打开默认 PDF

[main.cpp](main.cpp) 已经包含自动打开示例。把 `preview.pdf` 放到 `pdfViewQT.exe` 或 `pdfViewQT` 的旁边，运行时不用点按钮。

```cpp
// main.cpp 中选择其中一种写法。
const QString defaultPdfPath = QStringLiteral("preview.pdf");
// const QString defaultPdfPath = QStringLiteral("D:/PDF/检定证书.pdf");
// const QString defaultPdfPath = QStringLiteral("/home/user/PDF/检定证书.pdf");
// const QString defaultPdfPath = QString();
```

默认路径可以是绝对路径，也可以是相对于 **Qt 可执行文件目录** 的路径。默认文件存在时，窗口显示后自动预览。默认路径留空或文件不存在时，页面等待手动选择。

启动时可以用命令行覆盖默认路径。命令行的相对路径以启动命令所在的**工作目录**为准。

```powershell
# Windows PowerShell
.\pdfViewQT.exe "D:\PDF\检定证书.pdf"
```

```bash
# Linux x64 或 ARM64
./pdfViewQT "/home/user/PDF/检定证书.pdf"
```

### 3. 嵌入自己的 QWidget 页面

把 [pdfpreviewwidget.h](pdfpreviewwidget.h) 和 [pdfpreviewwidget.cpp](pdfpreviewwidget.cpp) 加入自己的 Qt Widgets 项目。Windows 的 qmake 项目增加 `win32: LIBS += -luser32`。然后把 `PdfPreviewWidget` 加到已有页面的布局里。

```cpp
#include "pdfpreviewwidget.h"
#include <QVBoxLayout>

// ui->viewPage 是当前项目中用于显示 PDF 的 QWidget。
// 如果 Designer 已给页面设置布局，直接使用 ui->viewPage->layout()。
auto *layout = new QVBoxLayout(ui->viewPage);
auto *preview = new PdfPreviewWidget(ui->viewPage);
layout->addWidget(preview);

// 在页面显示后，用业务代码已拿到的本地路径打开 PDF。
preview->openPdf(pdfPath);

// 返回列表或切换到无需预览的页面时调用。
// preview->closePreview();
```

窗口运行期间，`openPdf()` 会先关闭旧预览，再打开新文件。`closePreview()` 异步关闭预览进程，销毁控件时也会清理进程。缺少预览器、启动失败或当前环境无法内嵌时，程序会通过 `QDesktopServices::openUrl(QUrl::fromLocalFile(...))` 请求系统默认 PDF 程序打开文件。

## 构建和运行

需要 Qt Widgets 桌面套件和 qmake。用 Qt Creator 打开 `pdfViewQT.pro`，选择对应架构的套件，然后构建并运行。qmake 在运行时文件已准备好的情况下，会把当前平台的预览器复制到 `bin/debug` 或 `bin/release` 下的同名 `Libs/pdfView` 子目录。事后才加入预览器时，请重新运行 qmake 再构建。

已有 `PreView` 发布包时，解压后把对应程序放入上表的源码子目录即可。需要自己构建时，使用 `Libs/pdfView/src/PreView.csproj` 和 .NET 8 SDK。下面的 `dotnet publish` 命令生成自包含单文件；运行生成的预览器时，目标机需要相应的系统库。 [.NET 单文件发布文档](https://learn.microsoft.com/dotnet/core/deploying/single-file/overview)

下面的命令均从含 `pdfViewQT.pro` 的目录执行。


### 平台间的窗口与进程生命周期

- **Windows x64** 使用 `QProcess` 异步启动 `PreView.exe`，按 PID 枚举可见主窗口。在 Qt 区域大小变化时，用原生像素更新子窗口尺寸，关闭时给子窗口发送 `WM_CLOSE`。
- **Linux x64 / ARM64** 启动参数为 `<PDF路径> --qt-embed`。预览器在标准输出返回一行 `PREVIEW_WINDOW <十进制 XID>`，Qt 调用 `QWindow::fromWinId()` 和 `QWidget::createWindowContainer()`。关闭时由 Qt 关闭输入管道，预览器收到 EOF 后退出。
- 等待内嵌窗口最多 20 秒。页面上的关闭请求发出 3 秒后进程仍未退出时，Qt 会终止该进程。

### 常见问题

| 现象 | 检查方法 |
| --- | --- |
| PDF 在系统阅读器里打开 | 查看状态栏中的原因，检查 Qt 程序旁的 `Libs/pdfView` 目录、运行权限和 Linux `xcb` 插件 |
| Linux 提示 `Permission denied` | 对生成目录和运行目录中对应的 `PreView` 检查 `ls -l`，需要时执行 `chmod +x PreView` |
| Linux 提示 `Exec format error` | 对照 `uname -m` 和 `file PreView` 的架构，ARM64 机器应使用 `linux-arm64-single` 下的程序 |
| Linux 启动失败 | 检查桌面会话、`DISPLAY`、系统库及 .NET 单文件解包目录的写入权限 |
| Linux 找不到打印机 | 先用 `lpstat -e` 检查系统是否列出 CUPS 打印机 |

## 运行效果展示

### Windows x64

![win-x86](/images/win-x86.png)



