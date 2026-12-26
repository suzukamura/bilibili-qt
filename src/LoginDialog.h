#pragma once

#include <QDialog>
#include <QString>

class BiliClient;
class QLabel;
class QPushButton;
class QTimer;

class LoginDialog : public QDialog
{
    Q_OBJECT

public:
    explicit LoginDialog(BiliClient *client, QWidget *parent = nullptr);
    ~LoginDialog() override;

private slots:
    void generateQr();
    void pollQr();

private:
    void setStatus(const QString &text);

    BiliClient *m_client = nullptr;
    QLabel *m_qrLabel = nullptr;
    QLabel *m_statusLabel = nullptr;
    QPushButton *m_refreshButton = nullptr;
    QTimer *m_pollTimer = nullptr;
    QString m_qrKey;
    bool m_polling = false;
};
