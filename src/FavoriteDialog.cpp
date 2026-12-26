#include "FavoriteDialog.h"

#include "BiliClient.h"

#include <QDialogButtonBox>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QVBoxLayout>

FavoriteDialog::FavoriteDialog(BiliClient *client, const QString &mid, const QString &aid,
                               QWidget *parent)
    : QDialog(parent)
    , m_client(client)
    , m_mid(mid)
    , m_aid(aid)
{
    setWindowTitle(QStringLiteral("选择收藏夹"));
    resize(440, 500);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(new QLabel(QStringLiteral("勾选要加入的收藏夹，取消勾选会从对应收藏夹移除："),
                                this));

    m_list = new QListWidget(this);
    layout->addWidget(m_list, 1);

    m_status = new QLabel(this);
    m_status->setWordWrap(true);
    layout->addWidget(m_status);

    m_createButton = new QPushButton(QStringLiteral("新建收藏夹"), this);
    layout->addWidget(m_createButton);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_okButton = buttons->button(QDialogButtonBox::Ok);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_createButton, &QPushButton::clicked, this, &FavoriteDialog::createFolder);

    m_okButton->setEnabled(false);
    setStatus(QStringLiteral("正在加载收藏夹..."));

    QPointer<FavoriteDialog> self(this);
    QMetaObject::invokeMethod(
        this, [self]() { if (self) self->loadFolders(); }, Qt::QueuedConnection);
}

void FavoriteDialog::loadFolders()
{
    if (!m_client || m_client->cookieValue(QStringLiteral("SESSDATA")).isEmpty()) {
        setStatus(QStringLiteral("请先登录"));
        return;
    }

    QPointer<FavoriteDialog> self(this);
    m_client->loadFavoriteFolders(m_mid, m_aid,
                                  [self](const QList<FavoriteFolder> &folders,
                                         const QString &error) {
        if (!self)
            return;
        if (!error.isEmpty()) {
            self->setStatus(QStringLiteral("加载收藏夹失败：%1").arg(error));
            return;
        }
        self->fillFolders(folders);
        self->m_okButton->setEnabled(true);
    });
}

void FavoriteDialog::fillFolders(const QList<FavoriteFolder> &folders)
{
    m_list->clear();
    for (const FavoriteFolder &folder : folders) {
        QString text = folder.title;
        if (folder.mediaCount > 0)
            text += QStringLiteral("（%1 个视频）").arg(folder.mediaCount);
        if (folder.isPrivate)
            text += QStringLiteral(" · 私密");
        auto *item = new QListWidgetItem(text, m_list);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(folder.favState == 1 ? Qt::Checked : Qt::Unchecked);
        item->setData(Qt::UserRole, folder.id);
        item->setData(Qt::UserRole + 1, folder.favState);
    }
    m_status->setText(folders.isEmpty() ? QStringLiteral("当前没有收藏夹，可以新建一个")
                                        : QStringLiteral("已加载 %1 个收藏夹").arg(folders.size()));
}

void FavoriteDialog::createFolder()
{
    bool ok = false;
    const QString title = QInputDialog::getText(this, QStringLiteral("新建收藏夹"),
                                                QStringLiteral("收藏夹名称"),
                                                QLineEdit::Normal, {}, &ok);
    if (!ok || title.trimmed().isEmpty())
        return;

    m_createButton->setEnabled(false);
    setStatus(QStringLiteral("正在创建收藏夹..."));
    QPointer<FavoriteDialog> self(this);
    m_client->createFavoriteFolder(
        title.trimmed(), [self](bool success, const QString &message,
                                const FavoriteFolder &folder) {
            if (!self)
                return;
            self->m_createButton->setEnabled(true);
            if (!success) {
                self->setStatus(message);
                QMessageBox::warning(self, QStringLiteral("新建收藏夹失败"), message);
                return;
            }
            if (!folder.id.isEmpty()) {
                QString text = folder.title;
                if (folder.mediaCount > 0)
                    text += QStringLiteral("（%1 个视频）").arg(folder.mediaCount);
                auto *item = new QListWidgetItem(text, self->m_list);
                item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
                item->setCheckState(Qt::Checked);
                item->setData(Qt::UserRole, folder.id);
                item->setData(Qt::UserRole + 1, 0);
                self->m_status->setText(QStringLiteral("收藏夹“%1”已创建").arg(folder.title));
                self->m_list->scrollToItem(item);
            } else {
                self->loadFolders();
            }
        });
}

void FavoriteDialog::setStatus(const QString &text)
{
    m_status->setText(text);
}

QStringList FavoriteDialog::addedFolderIds() const
{
    QStringList result;
    for (int i = 0; i < m_list->count(); ++i) {
        const QListWidgetItem *item = m_list->item(i);
        if (item->data(Qt::UserRole + 1).toInt() == 0 && item->checkState() == Qt::Checked)
            result.append(item->data(Qt::UserRole).toString());
    }
    return result;
}

QStringList FavoriteDialog::removedFolderIds() const
{
    QStringList result;
    for (int i = 0; i < m_list->count(); ++i) {
        const QListWidgetItem *item = m_list->item(i);
        if (item->data(Qt::UserRole + 1).toInt() == 1 && item->checkState() == Qt::Unchecked)
            result.append(item->data(Qt::UserRole).toString());
    }
    return result;
}

bool FavoriteDialog::hasSelectedFolder() const
{
    for (int i = 0; i < m_list->count(); ++i) {
        if (m_list->item(i)->checkState() == Qt::Checked)
            return true;
    }
    return false;
}
