#ifndef CODEVIEW_H
#define CODEVIEW_H

#include <QWidget>
#include <QStringList>

// Shows an algorithm's pseudocode and highlights the line being executed.
class CodeView : public QWidget
{
    Q_OBJECT
public:
    explicit CodeView(QWidget *parent = nullptr);

    void setCode(const QString &title, const QStringList &lines);
    void setCurrentLine(int line);   // -1 = no highlight

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QString title;
    QStringList lines;
    int currentLine = -1;
    QFont codeFont;
    QFont titleFont;
};

#endif // CODEVIEW_H
