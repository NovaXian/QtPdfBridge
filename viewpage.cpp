#include "viewpage.h"
#include "ui_viewpage.h"

#include <QFileDialog>

ViewPage::ViewPage(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::ViewPage)
{
    ui->setupUi(this);

    // 手动打开示例。如果已有导出的 PDF 路径时，可以直接调用：
    // openPdf(QStringLiteral("D:/PDF/检定证书.pdf"));
    // Linux 示例：openPdf(QStringLiteral("/home/user/PDF/检定证书.pdf"));
    connect(ui->openButton, &QPushButton::clicked, this, [this] {
        const QString pdfPath = QFileDialog::getOpenFileName(
            this, tr("选择 PDF"), QString(), tr("PDF 文件 (*.pdf)"));
        if (!pdfPath.isEmpty())
            openPdf(pdfPath);
    });
    connect(ui->closeButton, &QPushButton::clicked, ui->preview, &PdfPreviewWidget::closePreview);
    connect(ui->preview, &PdfPreviewWidget::statusChanged, this, [this](const QString &message) {
        ui->statusbar->showMessage(message);
    });
}

ViewPage::~ViewPage()
{
    delete ui;
}

void ViewPage::openPdf(const QString &pdfPath)
{
    // 导出完成后，将本地 PDF 路径交给窗口内的预览控件。
    ui->preview->openPdf(pdfPath);
}

