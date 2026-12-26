#include "LoginDialog.h"

#include "BiliClient.h"
#include "QrCodeImage.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPointer>
#include <QPixmap>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

LoginDialog::LoginDialog(BiliClient *client, QWidget *parent)
    : QDialog(parent)
    , m_client(client)
    , m_pollTimer(new QTimer(this))
{
    setWindowTitle(QStringLiteral("登录哔哩哔哩"));
    setModal(true);
    resize(400, 560);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(new QLabel(QStringLiteral("请使用哔哩哔哩手机客户端扫码登录"), this));

    m_qrLabel = new QLabel(this);
    m_qrLabel->setFixedSize(360, 360);
    m_qrLabel->setAlignment(Qt::AlignCenter);
    m_qrLabel->setText(QStringLiteral("正在获取二维码..."));
    layout->addWidget(m_qrLabel, 0, Qt::AlignHCenter);

    m_statusLabel = new QLabel(this);
    m_statusLabel->setAlignment(Qt::AlignCenter);
    m_statusLabel->setWordWrap(true);
    m_statusLabel->setMinimumHeight(36);
    layout->addWidget(m_statusLabel);

    auto *buttons = new QHBoxLayout;
    m_refreshButton = new QPushButton(QStringLiteral("刷新二维码"), this);
    auto *closeButton = new QPushButton(QStringLiteral("关闭"), this);
    buttons->addWidget(m_refreshButton);
    buttons->addWidget(closeButton);
    layout->addLayout(buttons);

    connect(m_refreshButton, &QPushButton::clicked, this, &LoginDialog::generateQr);
    connect(closeButton, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_pollTimer, &QTimer::timeout, this, &LoginDialog::pollQr);
    m_pollTimer->setInterval(1600);

    QTimer::singleShot(0, this, &LoginDialog::generateQr);
}

LoginDialog::~LoginDialog()
{
    m_pollTimer->stop();
}

void LoginDialog::setStatus(const QString &text)
{
    m_statusLabel->setText(text);
}

void LoginDialog::generateQr()
{
    m_pollTimer->stop();
    m_qrKey.clear();
    m_refreshButton->setEnabled(false);
    m_qrLabel->setPixmap({});
    m_qrLabel->setText(QStringLiteral("正在获取二维码..."));
    setStatus({});

    QPointer<LoginDialog> self(this);
    m_client->generateLoginQr([self](const QString &url, const QString &key,
                                     const QString &error) {
        if (!self)
            return;
        self->m_refreshButton->setEnabled(true);
        if (!error.isEmpty()) {
            self->m_qrLabel->setText(QStringLiteral("二维码获取失败"));
            self->setStatus(error);
            return;
        }

        const QPixmap pixmap = renderQrCode(url);
        if (pixmap.isNull()) {
            self->m_qrLabel->setText(QStringLiteral("二维码生成失败"));
            self->setStatus(QStringLiteral("无法生成登录二维码"));
            return;
        }

        self->m_qrKey = key;
        self->m_qrLabel->setPixmap(pixmap);
        self->setStatus(QStringLiteral("请使用哔哩哔哩手机客户端扫码"));
        self->m_pollTimer->start();
    });
}

void LoginDialog::pollQr()
{
    if (m_polling || m_qrKey.isEmpty())
        return;

    m_polling = true;
    QPointer<LoginDialog> self(this);
    m_client->pollLoginQr(m_qrKey, [self](QrPollState state, const QString &message) {
        if (!self)
            return;
        self->m_polling = false;

        switch (state) {
        case QrPollState::Waiting:
        case QrPollState::Scanned:
            self->setStatus(message);
            break;
        case QrPollState::Expired:
            self->m_pollTimer->stop();
            self->m_qrKey.clear();
            self->setStatus(message);
            break;
        case QrPollState::Success:
            self->m_pollTimer->stop();
            self->setStatus(message);
            self->accept();
            break;

        case QrPollState::Error:
            self->setStatus(message);
            break;
        }
    });
}
