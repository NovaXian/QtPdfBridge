#ifndef VIEWPAGE_H
#define VIEWPAGE_H

#include <QMainWindow>

QT_BEGIN_NAMESPACE
namespace Ui { class ViewPage; }
QT_END_NAMESPACE

class ViewPage : public QMainWindow
{
    Q_OBJECT

public:
    explicit ViewPage(QWidget *parent = nullptr);
    ~ViewPage() override;

    void openPdf(const QString &pdfPath);

private:
    Ui::ViewPage *ui;
};
#endif // VIEWPAGE_H
