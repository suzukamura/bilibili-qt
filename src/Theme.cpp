#include "Theme.h"

#include <QApplication>
#include <QColor>
#include <QIcon>
#include <QPalette>
#include <QStyle>
#include <QStyleFactory>

namespace theme {

QString applicationStyleSheet()
{
    return QStringLiteral(R"QSS(
QMainWindow,
QWidget#centralWidget,
QWidget#browsePage,
QWidget#videoPage,
QWidget#gridContainer,
QWidget#videoHolder,
QWidget#videoContent {
    background: #ffffff;
    color: #18191c;
}


QFrame#sideBar {
    background: #ffffff;
    border: none;
    border-right: 1px solid #eef0f2;
}

QWidget#mainArea,
QWidget#dynamicPage,
QWidget#profilePage,
QWidget#settingsPage,
QWidget#profileRootStack,
QWidget#profileLoginPage,
QWidget#profileHolder,
QWidget#profileContent,
QWidget#profileTabStack,
QWidget#dynamicContent,
QWidget#settingsContent {
    background: #ffffff;
    color: #18191c;
}

QWidget#profileTabStack > QWidget {
    background: #ffffff;
}

QScrollArea#dynamicScroll,
QScrollArea#profileScroll,
QScrollArea#settingsScroll {
    background: #ffffff;
    border: none;
}

QToolButton#sidebarButton {
    background: transparent;
    border: none;
    color: #61666d;
    font-size: 11px;
    padding: 4px 0;
    border-radius: 10px;
}

QToolButton#sidebarButton:hover {
    background: #f6f7f8;
}

QToolButton#sidebarButton:checked {
    color: #fb7299;
    font-weight: 600;
}

QToolButton#sidebarIconButton,
QToolButton#sidebarAvatarButton {
    background: transparent;
    border: none;
    border-radius: 10px;
    padding: 3px;
}

QToolButton#sidebarIconButton:hover,
QToolButton#sidebarAvatarButton:hover {
    background: #f6f7f8;
}

QLabel#pageTitle {
    color: #18191c;
    font-size: 22px;
    font-weight: 700;
}

QLabel#profileBanner {
    background: qlineargradient(x1: 0, y1: 0, x2: 1, y2: 0,
                                stop: 0 #dff0ff, stop: 0.5 #ffe4ec, stop: 1 #e8e4ff);
}

QLabel#profileName {
    color: #18191c;
    font-size: 20px;
    font-weight: 700;
}

QLabel#profileLevel {
    background: #fff1f4;
    color: #fb7299;
    border-radius: 8px;
    padding: 1px 7px;
    font-size: 11px;
    font-weight: 600;
}

QLabel#profileUid {
    color: #9499a0;
    font-size: 12px;
}

QLabel#profileVip {
    background: #fb7299;
    color: #ffffff;
    border-radius: 8px;
    padding: 1px 7px;
    font-size: 11px;
    font-weight: 600;
}

QLabel#profileSign {
    color: #9499a0;
    font-size: 13px;
}

QLabel#profileStatNumber {
    color: #18191c;
    font-size: 16px;
    font-weight: 700;
}

QLabel#profileStatLabel {
    color: #9499a0;
    font-size: 12px;
}

QLabel#profileLoginHint {
    color: #9499a0;
    font-size: 15px;
}

QPushButton#profileTab {
    background: transparent;
    border: none;
    border-bottom: 2px solid transparent;
    color: #61666d;
    font-size: 14px;
    padding: 8px 4px;
}

QPushButton#profileTab:hover {
    color: #fb7299;
}

QPushButton#profileTab:checked {
    color: #fb7299;
    border-bottom: 2px solid #fb7299;
    font-weight: 600;
}

QFrame#dynamicCard {
    background: #ffffff;
    border: 1px solid #eef0f2;
    border-radius: 8px;
}

QLabel#dynamicAvatar {
    background: transparent;
}

QLabel#dynamicAuthor {
    color: #18191c;
    font-size: 14px;
    font-weight: 600;
}

QLabel#dynamicTime {
    color: #9499a0;
    font-size: 12px;
}

QLabel#dynamicType {
    background: #fff1f4;
    color: #fb7299;
    border-radius: 8px;
    padding: 2px 8px;
    font-size: 11px;
}

QLabel#dynamicText {
    color: #18191c;
    font-size: 14px;
}

QLabel#dynamicImage {
    background: #f1f2f3;
    border-radius: 6px;
}

QPushButton#dynamicVideoButton {
    background: #f6f7f8;
    border: 1px solid #e3e5e7;
    border-radius: 8px;
    color: #18191c;
    font-size: 13px;
    padding: 8px 12px;
    text-align: left;
}

QPushButton#dynamicVideoButton:hover {
    background: #f1f2f3;
}

QFrame#dynamicOrig {
    background: #f6f7f8;
    border: none;
    border-radius: 8px;
}

QLabel#dynamicOrigAuthor {
    color: #61666d;
    font-size: 12px;
    font-weight: 600;
}

QLabel#dynamicStats {
    color: #9499a0;
    font-size: 12px;
}

QLabel#dynamicStatus {
    color: #9499a0;
    font-size: 14px;
    padding: 16px;
}

QLabel#settingsSection {
    color: #61666d;
    font-size: 13px;
    font-weight: 600;
    margin-top: 10px;
}

QLabel#settingsLabel {
    color: #18191c;
    font-size: 14px;
}

QLabel#settingsHint {
    color: #9499a0;
    font-size: 12px;
}

QComboBox#settingsCombo {
    background: #ffffff;
    border: 1px solid #e3e5e7;
    border-radius: 6px;
    padding: 5px 10px;
    color: #18191c;
    min-height: 28px;
}

QComboBox#settingsCombo:hover {
    border: 1px solid #fb7299;
}

QFrame#topBar {
    background: #ffffff;
    border: none;
    border-bottom: 1px solid #e3e5e7;
}

QLabel#logo {
    color: #fb7299;
    font-size: 27px;
    font-weight: 700;
}

QPushButton#navButton,
QPushButton#navButtonActive {
    background: transparent;
    border: none;
    color: #18191c;
    font-size: 15px;
    padding: 8px 10px;
}

QPushButton#navButtonActive {
    font-weight: 600;
}

QPushButton#navButton:hover,
QPushButton#navButtonActive:hover {
    color: #fb7299;
}

QPushButton#navButton:disabled {
    color: #c9ccd0;
}

QLineEdit#searchEdit {
    background: #f1f2f3;
    border: 1px solid #f1f2f3;
    border-radius: 20px;
    padding: 9px 14px;
    color: #18191c;
    font-size: 14px;
    selection-background-color: #fb7299;
    selection-color: #ffffff;
}

QLineEdit#searchEdit:focus {
    background: #ffffff;
    border: 1px solid #fb7299;
}

QLabel#avatarLabel {
    background: transparent;
}

QLabel#accountLabel {
    color: #61666d;
    font-size: 13px;
}

QPushButton#loginButton {
    background: #fb7299;
    color: #ffffff;
    border: none;
    border-radius: 17px;
    padding: 7px 18px;
    font-weight: 600;
}

QPushButton#loginButton:hover {
    background: #f25d8e;
}

QPushButton#linkButton {
    background: transparent;
    border: none;
    color: #61666d;
    padding: 5px 4px;
    font-size: 13px;
}

QPushButton#linkButton:hover {
    color: #fb7299;
}

QPushButton#categoryChip {
    background: #f6f7f8;
    border: none;
    border-radius: 15px;
    padding: 6px 14px;
    color: #61666d;
    font-size: 13px;
}

QPushButton#categoryChip:hover {
    background: #e3e5e7;
    color: #18191c;
}

QPushButton#categoryChip:checked {
    background: #fff1f4;
    color: #fb7299;
    font-weight: 600;
}

QScrollArea#browseScroll,
QScrollArea#videoScroll {
    background: #ffffff;
    border: none;
}

QFrame#videoCard {
    background: transparent;
    border: none;
    border-radius: 8px;
}

QFrame#videoCard:hover {
    background: #f6f7f8;
}

QLabel#cardTitle {
    color: #18191c;
    font-size: 14px;
}



QLabel#cardMeta {
    color: #9499a0;
    font-size: 12px;
}

QLabel#emptyLabel {
    color: #9499a0;
    font-size: 14px;
}

QLabel#videoTitle {
    color: #18191c;
    font-size: 22px;
    font-weight: 600;
}


QPushButton#actionButton {
    background: #f1f2f3;
    color: #18191c;
    border: none;
    border-radius: 17px;
    padding: 8px 16px;
    font-size: 13px;
}

QPushButton#actionButton:hover {
    background: #e3e5e7;
}

QPushButton#actionButton[active="true"] {
    background: #fff1f4;
    color: #fb7299;
    font-weight: 600;
}

QTextEdit#commentInput {
    background: #f6f7f8;
    border: none;
    border-radius: 8px;
    padding: 10px;
    color: #18191c;
    font-size: 13px;
}

QLabel#commentAuthor {
    color: #18191c;
    font-size: 13px;
    font-weight: 600;
}

QLabel#commentTime {
    color: #9499a0;
    font-size: 12px;
}

QLabel#commentText {
    color: #18191c;
    font-size: 13px;
}

QLabel#commentReplyCount,
QLabel#commentStatus {
    color: #9499a0;
    font-size: 12px;
}

QWidget#commentThread {
    background: #ffffff;
    border-bottom: 1px solid #eef0f2;
}

QPushButton#commentAction {
    background: transparent;
    border: none;
    color: #9499a0;
    padding: 2px 4px;
    font-size: 12px;
}

QPushButton#commentAction:hover {
    color: #fb7299;
}

QPushButton#commentReplyMore {
    background: transparent;
    border: none;
    color: #fb7299;
    padding: 2px 4px;
    font-size: 12px;
    text-align: left;
}

QPushButton#commentReplyMore:hover {
    color: #ff8fb0;
}

QCheckBox {
    color: #61666d;
    font-size: 13px;
    spacing: 6px;
}

QLabel#videoMeta {
    color: #9499a0;
    font-size: 13px;
}

QLabel#sectionTitle {
    color: #18191c;
    font-size: 16px;
    font-weight: 600;
    margin-top: 8px;
}

QTextEdit#videoDesc {
    background: #f6f7f8;
    border: none;
    border-radius: 8px;
    padding: 12px;
    color: #5c6168;
    font-size: 13px;
}

QPushButton#backButton {
    background: transparent;
    border: none;
    color: #61666d;
    padding: 6px 8px;
    font-size: 14px;
}

QPushButton#backButton:hover {
    color: #fb7299;
}

QPushButton#moreButton {
    background: #f1f2f3;
    border: none;
    border-radius: 18px;
    padding: 8px 24px;
    color: #61666d;
    font-size: 13px;
}

QPushButton#moreButton:hover {
    background: #e3e5e7;
    color: #18191c;
}

QPushButton#moreButton:disabled {
    background: #f6f7f8;
    color: #c0c4cc;
}

QWidget#playerTopBar {
    background: qlineargradient(x1: 0, y1: 0, x2: 0, y2: 1,
                                stop: 0 rgba(0, 0, 0, 155),
                                stop: 1 rgba(0, 0, 0, 0));
}

QWidget#playerBottomBar {
    background: qlineargradient(x1: 0, y1: 0, x2: 0, y2: 1,
                                stop: 0 rgba(0, 0, 0, 0),
                                stop: 0.35 rgba(0, 0, 0, 95),
                                stop: 1 rgba(0, 0, 0, 215));
}

QLabel#playerAvatar {
    background: transparent;
}

QLabel#playerAuthor {
    color: #ffffff;
    font-size: 14px;
    font-weight: 600;
}

QLabel#playerRole {
    color: rgba(255, 255, 255, 190);
    font-size: 12px;
}

QLabel#playerTitle {
    color: #ffffff;
    font-size: 21px;
    font-weight: 700;
}

QLabel#playerTime,
QLabel#playerSegment {
    color: rgba(255, 255, 255, 225);
    font-size: 12px;
}

QPushButton#playerIconButton {
    background: transparent;
    border: none;
    border-radius: 18px;
}

QPushButton#playerIconButton:hover {
    background: rgba(255, 255, 255, 36);
}

QPushButton#playerCenterPlay {
    background: rgba(0, 0, 0, 105);
    border: 2px solid rgba(255, 255, 255, 105);
    border-radius: 34px;
}

QPushButton#playerCenterPlay:hover {
    background: rgba(0, 0, 0, 160);
}

QComboBox#playerQuality {
    background: transparent;
    border: none;
    border-radius: 4px;
    padding: 2px 6px;
    color: #ffffff;
    min-height: 0;
    font-size: 12px;
}

QComboBox#playerQuality:hover {
    background: rgba(255, 255, 255, 36);
}

QComboBox#playerQuality::drop-down {
    border: none;
    width: 16px;
}

QComboBox#playerQuality::down-arrow {
    image: none;
}

QComboBox#playerQuality QAbstractItemView {
    background: #ffffff;
    color: #18191c;
    border: 1px solid #e3e5e7;
    border-radius: 6px;
    padding: 4px;
    outline: none;
    selection-background-color: #fff1f4;
    selection-color: #fb7299;
}

QSlider#playerProgress {
    min-height: 22px;
}

QSlider#playerProgress::groove:horizontal {
    height: 3px;
    background: rgba(255, 255, 255, 95);
    border-radius: 1px;
}

QSlider#playerProgress::sub-page:horizontal {
    background: #fb7299;
    border-radius: 1px;
}

QSlider#playerProgress::handle:horizontal {
    background: #ffffff;
    width: 11px;
    height: 11px;
    margin: -4px 0;
    border-radius: 5px;
}

QSlider#playerVolume {
    min-height: 22px;
}

QSlider#playerVolume::groove:horizontal {
    height: 4px;
    background: rgba(255, 255, 255, 105);
    border-radius: 2px;
}

QSlider#playerVolume::sub-page:horizontal {
    background: #ffffff;
    border-radius: 2px;
}

QSlider#playerVolume::handle:horizontal {
    background: #ffffff;
    width: 12px;
    height: 12px;
    margin: -4px 0;
    border-radius: 6px;
}

QLabel#selectorLabel {
    color: #61666d;
    font-size: 13px;
}

QComboBox {
    background: #ffffff;
    border: 1px solid #e3e5e7;
    border-radius: 6px;
    padding: 5px 10px;
    color: #18191c;
    min-height: 28px;
}

QComboBox:hover {
    border: 1px solid #fb7299;
}

QComboBox::drop-down {
    border: none;
    width: 22px;
}

QComboBox QAbstractItemView {
    background: #ffffff;
    color: #18191c;
    border: 1px solid #e3e5e7;
    selection-background-color: #fff1f4;
    selection-color: #fb7299;
    outline: none;
}

QSlider::groove:horizontal {
    height: 4px;
    background: #e3e5e7;
    border-radius: 2px;
}

QSlider::sub-page:horizontal {
    background: #fb7299;
    border-radius: 2px;
}

QSlider::handle:horizontal {
    background: #fb7299;
    width: 14px;
    height: 14px;
    margin: -5px 0;
    border-radius: 7px;
}


QToolButton#danmakuToolButton {
    background: transparent;
    border: none;
    border-radius: 6px;
    padding: 2px;
}

QToolButton#danmakuToolButton:hover {
    background: #f1f2f3;
}

QLineEdit#danmakuInput {
    background: #f1f2f3;
    border: 1px solid #f1f2f3;
    border-radius: 18px;
    padding: 5px 14px;
    color: #18191c;
    font-size: 13px;
    min-height: 28px;
}

QLineEdit#danmakuInput:focus {
    background: #ffffff;
    border: 1px solid #00aeec;
}

QPushButton#danmakuEtiquette {
    background: transparent;
    border: none;
    color: #9499a0;
    font-size: 12px;
    padding: 4px 2px;
}

QPushButton#danmakuEtiquette:hover {
    color: #00aeec;
}

QPushButton#danmakuSendButton {
    background: #00aeec;
    color: #ffffff;
    border: none;
    border-radius: 18px;
    padding: 6px 18px;
    font-size: 13px;
    font-weight: 600;
}

QPushButton#danmakuSendButton:hover {
    background: #00a1d6;
}

QPushButton#danmakuSendButton:disabled {
    background: #a8dfef;
}

QScrollBar:vertical {
    background: transparent;
    width: 10px;
    margin: 0;
}

QScrollBar::handle:vertical {
    background: #d9dce0;
    border-radius: 5px;
    min-height: 30px;
}

QScrollBar::handle:vertical:hover {
    background: #c0c4cc;
}

QScrollBar::add-line:vertical,
QScrollBar::sub-line:vertical {
    height: 0;
}

QStatusBar {
    background: #ffffff;
    color: #8b929b;
    border-top: 1px solid #e3e5e7;
}

QStatusBar::item {
    border: none;
}

QToolTip {
    background: #ffffff;
    color: #18191c;
    border: 1px solid #e3e5e7;
    padding: 4px;
}
)QSS");
}

void apply(QApplication &application)
{
    if (QStyle *style = QStyleFactory::create(QStringLiteral("Fusion")))
        application.setStyle(style);

    QPalette palette;
    palette.setColor(QPalette::Window, QColor(QStringLiteral("#ffffff")));
    palette.setColor(QPalette::WindowText, QColor(QStringLiteral("#18191c")));
    palette.setColor(QPalette::Base, QColor(QStringLiteral("#ffffff")));
    palette.setColor(QPalette::AlternateBase, QColor(QStringLiteral("#f6f7f8")));
    palette.setColor(QPalette::Text, QColor(QStringLiteral("#18191c")));
    palette.setColor(QPalette::Button, QColor(QStringLiteral("#ffffff")));
    palette.setColor(QPalette::ButtonText, QColor(QStringLiteral("#18191c")));
    palette.setColor(QPalette::Highlight, QColor(QStringLiteral("#fb7299")));
    palette.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#ffffff")));
    palette.setColor(QPalette::ToolTipBase, QColor(QStringLiteral("#ffffff")));
    palette.setColor(QPalette::ToolTipText, QColor(QStringLiteral("#18191c")));
    palette.setColor(QPalette::PlaceholderText, QColor(QStringLiteral("#9499a0")));
    application.setPalette(palette);
    application.setStyleSheet(applicationStyleSheet());

    const QIcon icon = QIcon::fromTheme(QStringLiteral("video-x-generic"));
    if (!icon.isNull())
        application.setWindowIcon(icon);
}

} // namespace theme
