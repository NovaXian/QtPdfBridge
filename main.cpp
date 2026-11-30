#include "viewpage.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QStringList>
#include <QTimer>

namespace {

// 默认预览文件。相对路径以 Qt 程序所在目录为准。
// 也可以设置 QStringLiteral("D:/PDF/检定证书.pdf") 或 QStringLiteral("/home/user/PDF/检定证书.pdf")。
// 填空字符串可关闭自动预览。默认文件存在时，程序启动后直接打开。
const QString defaultPdfPath = QStringLiteral("preview.pdf");

} // namespace

int main(int argc, char *argv[])
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
#endif
    QApplication app(argc, argv);
    ViewPage page;
    page.show();

    // 示例：pdfViewQT "D:/PDF/检定证书.pdf"
    // 命令行路径优先。命令行传入的相对路径以启动时的工作目录为准。
    const QStringList arguments = app.arguments();
    QString startupPdfPath;
    if (arguments.size() > 1) {
        startupPdfPath = arguments.at(1);
    } else if (!defaultPdfPath.isEmpty()) {
        const QDir appDir(QCoreApplication::applicationDirPath());
        const QString path = appDir.absoluteFilePath(defaultPdfPath);
        if (QFileInfo(path).isFile())
            startupPdfPath = path;
    }

    if (!startupPdfPath.isEmpty()) {
        // 先显示 ViewPage，再交给 openPdf 启动 PreView。
        QTimer::singleShot(0, &page, [&page, startupPdfPath] { page.openPdf(startupPdfPath); });
    }
    return app.exec();
}
