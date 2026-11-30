#ifndef PDFPREVIEWWIDGET_H
#define PDFPREVIEWWIDGET_H

#include <QProcess>
#include <QTimer>
#include <QWidget>

class QLabel;
class QVBoxLayout;

class PdfPreviewWidget : public QWidget
{
    Q_OBJECT

public:
    explicit PdfPreviewWidget(QWidget *parent = nullptr);
    ~PdfPreviewWidget() override;

public slots:
    void openPdf(const QString &pdfPath);
    void closePreview();

signals:
    void statusChanged(const QString &message);

private:
    void startPreview(const QString &pdfPath);
    void readPreviewOutput();
    void findWindowsPreview();
    void embedWindow(WId windowId);
    void requestStop();
    void askProcessToExit();
    void processFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void openWithSystemViewer(const QString &pdfPath, const QString &reason);
    void showStatus(const QString &message);

    QLabel *m_placeholder;
    QVBoxLayout *m_layout;
    QProcess m_process;
    QTimer m_windowPoll;
    QTimer m_startTimeout;
    QTimer m_stopTimeout;
    QWidget *m_container = nullptr;
    WId m_windowId = 0;
    QString m_pdfPath;
    QString m_pendingPdfPath;
    QString m_startError;
    bool m_stopping = false;
};

#endif // PDFPREVIEWWIDGET_H
