#pragma once

#include "Models.h"

#include <QDialog>
#include <QStringList>

class BiliClient;
class QLabel;
class QListWidget;
class QPushButton;

class FavoriteDialog : public QDialog
{
public:
    FavoriteDialog(BiliClient *client, const QString &mid, const QString &aid,
                   QWidget *parent = nullptr);

    QStringList addedFolderIds() const;
    QStringList removedFolderIds() const;
    bool hasSelectedFolder() const;

private:
    void loadFolders();
    void fillFolders(const QList<FavoriteFolder> &folders);
    void createFolder();
    void setStatus(const QString &text);

    BiliClient *m_client = nullptr;
    QString m_mid;
    QString m_aid;
    QListWidget *m_list = nullptr;
    QLabel *m_status = nullptr;
    QPushButton *m_createButton = nullptr;
    QPushButton *m_okButton = nullptr;
};
