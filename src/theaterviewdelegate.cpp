#include "theaterviewdelegate.h"
#include <QPainter>
#include <QFileInfo>
#include <QDir>
#include <QDateTime>
#include <QIcon>
#include <QAbstractProxyModel>
#include "tagmanager.h"
#include "filepanel.h"
#include <QProcess>
#include <QTimer>
#include <QSettings>
#include <QDebug>

TheaterViewDelegate::TheaterViewDelegate(QObject* parent) : RenameItemDelegate(parent) {}

void TheaterViewDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const {
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);

    QRect rect = option.rect;
    bool isSelected = option.state & QStyle::State_Selected;
    bool isHovered = option.state & QStyle::State_MouseOver;

    QColor bgCol = QColor("#181825");
    if (isSelected) {
        bgCol = QColor("#2d3149");
    } else if (isHovered) {
        bgCol = QColor("#313244");
    }

    painter->setBrush(bgCol);
    QPen borderPen(isSelected ? QColor("#89b4fa") : QColor("#313244"), isSelected ? 2 : 1);
    painter->setPen(borderPen);
    painter->drawRoundedRect(rect.adjusted(3, 3, -3, -3), 8, 8);

    QModelIndex col0 = index.siblingAtColumn(0);
    QString path;
    const FileFilterProxyModel* filterModel = nullptr;
    const QAbstractItemModel* m = index.model();
    QModelIndex mappedIndex = col0;

    while (m) {
        if (const QAbstractProxyModel* proxy = qobject_cast<const QAbstractProxyModel*>(m)) {
            if (const FileFilterProxyModel* ffm = qobject_cast<const FileFilterProxyModel*>(proxy)) {
                filterModel = ffm;
            }
            mappedIndex = proxy->mapToSource(mappedIndex);
            m = proxy->sourceModel();
        } else {
            break;
        }
    }

    if (m) {
        if (const QFileSystemModel* fsm = qobject_cast<const QFileSystemModel*>(m)) {
            path = fsm->filePath(mappedIndex);
        }
    }

    if (path.isEmpty()) {
        path = col0.data(Qt::UserRole).toString();
        if (path.isEmpty()) {
            path = col0.data(Qt::DisplayRole).toString();
        }
    }
    QFileInfo info(path);

    bool hasCover = false;
    if (filterModel) {
        hasCover = filterModel->hasCasingCover(path);
    }

    int imageH = qMax(40, rect.height() - 40);
    QRect imageRect(rect.x() + 8, rect.y() + 8, rect.width() - 16, imageH);

    // Query DecorationRole to trigger the asynchronous casing runnable inside the model
    QIcon icon = col0.data(Qt::DecorationRole).value<QIcon>();

    // Handle hover animation state
    if (isHovered) {
        QWidget* view = option.widget ? const_cast<QWidget*>(option.widget) : nullptr;
        startHoverAnimation(path, view);
    } else if (m_activeHoverPath == path) {
        stopHoverAnimation();
    }

    bool hasHoverFrames = isHovered && (m_activeHoverPath == path) && m_hoverFramesCache.contains(path) && !m_hoverFramesCache[path].isEmpty();

    if (hasHoverFrames) {
        int idx = m_hoverFrameIndex % m_hoverFramesCache[path].size();
        QPixmap currentFrame = m_hoverFramesCache[path][idx];
        painter->save();
        painter->setClipRect(imageRect.adjusted(1, 1, -1, -1));
        painter->drawPixmap(imageRect, currentFrame.scaled(imageRect.size(), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
        painter->restore();
    } else if (hasCover && !icon.isNull()) {
        bool painted = false;
        if (isHovered && filterModel) {
            QSettings settings("Amifiles", "Amifiles");
            QString casingType = settings.value("music_showcase/casing_type", "cd").toString();
            if (casingType == "vinyl") {
                QString artPath = filterModel->getCasingArtPath(path);
                int casingInt = filterModel->getCasingType(path);
                QString hoverKey = artPath + "_" + QString::number(casingInt) + "_hover";
                if (filterModel->hasCachedCasingIcon(hoverKey)) {
                    QIcon hoverIcon = filterModel->getCachedCasingIcon(hoverKey);
                    hoverIcon.paint(painter, imageRect, Qt::AlignCenter);
                    painted = true;
                }
            }
        }
        if (!painted) {
            icon.paint(painter, imageRect, Qt::AlignCenter);
        }
    } else {
        QLinearGradient posterGrad(imageRect.topLeft(), imageRect.bottomRight());
        posterGrad.setColorAt(0.0, QColor("#1e1e2e"));
        posterGrad.setColorAt(1.0, QColor("#11111b"));
        painter->setBrush(posterGrad);
        painter->setPen(QPen(QColor("#45475a"), 1));
        painter->drawRoundedRect(imageRect, 6, 6);

        painter->setPen(QPen(QColor("#585b70"), 2));
        painter->setBrush(QColor("#313244"));
        int cx = imageRect.center().x();
        int cy = imageRect.center().y() - 15;
        
        if (info.isDir()) {
            painter->drawRect(cx - 20, cy - 15, 40, 30);
            painter->drawEllipse(cx - 10, cy - 5, 8, 8);
            painter->drawEllipse(cx + 10, cy - 5, 8, 8);
        } else {
            painter->drawRect(cx - 15, cy - 20, 30, 40);
            painter->drawLine(cx - 8, cy - 10, cx + 8, cy - 10);
            painter->drawLine(cx - 8, cy, cx + 8, cy);
            painter->drawLine(cx - 8, cy + 10, cx + 8, cy + 10);
        }

        QFont titleFont = painter->font();
        titleFont.setPointSize(7);
        titleFont.setBold(true);
        painter->setFont(titleFont);
        painter->setPen(QColor("#a6adc8"));
        
        QString baseTitle = info.fileName();
        QFontMetrics fmTitle(titleFont);
        QString elTitle = fmTitle.elidedText(baseTitle, Qt::ElideRight, imageRect.width() - 12);
        painter->drawText(QRect(imageRect.x() + 6, cy + 30, imageRect.width() - 12, 50), Qt::AlignCenter | Qt::TextWordWrap, elTitle);
    }

    if (m_isCinemaMode) {
        QString lowerName = info.fileName().toLower();
        QString badgeText;
        QColor badgeBg = QColor("#313244");
        QColor badgeFg = QColor("#cdd6f4");

        if (lowerName.contains("2160p") || lowerName.contains("4k") || lowerName.contains("uhd")) {
            badgeText = "4K UHD";
            badgeBg = QColor("#89b4fa");
            badgeFg = QColor("#11111b");
        } else if (lowerName.contains("1080p") || lowerName.contains("fhd")) {
            badgeText = "1080p";
            badgeBg = QColor("#a6e3a1");
            badgeFg = QColor("#11111b");
        } else if (lowerName.contains("720p")) {
            badgeText = "720p";
            badgeBg = QColor("#f9e2af");
            badgeFg = QColor("#11111b");
        } else if (info.isDir()) {
            QRegularExpression seasonRegex("^season[\\s_\\-]*([0-9]+)$", QRegularExpression::CaseInsensitiveOption);
            QRegularExpressionMatch sMatch = seasonRegex.match(info.fileName());
            if (sMatch.hasMatch()) {
                badgeText = QString("SEASON %1").arg(sMatch.captured(1).rightJustified(2, '0'));
                badgeBg = QColor("#cba6f7");
                badgeFg = QColor("#11111b");
            } else {
                badgeText = "CINEMA";
                badgeBg = QColor("#b4befe");
                badgeFg = QColor("#11111b");
            }
        }

        if (!badgeText.isEmpty()) {
            painter->save();
            QFont badgeFont = painter->font();
            badgeFont.setPointSize(7);
            badgeFont.setBold(true);
            painter->setFont(badgeFont);

            QFontMetrics bfm(badgeFont);
            int bw = bfm.horizontalAdvance(badgeText) + 10;
            int bh = 16;
            QRect badgeRect(imageRect.right() - bw - 4, imageRect.top() + 4, bw, bh);

            painter->setBrush(badgeBg);
            painter->setPen(Qt::NoPen);
            painter->drawRoundedRect(badgeRect, 4, 4);

            painter->setPen(badgeFg);
            painter->drawText(badgeRect, Qt::AlignCenter, badgeText);
            painter->restore();
        }

        // Paint Watch Status Badge (Top-Left)
        QSettings settings("Amifiles", "Amifiles");
        bool isWatched = settings.value("watched/" + path, false).toBool();
        if (isWatched) {
            painter->save();
            QFont wFont = painter->font();
            wFont.setPointSize(7);
            wFont.setBold(true);
            painter->setFont(wFont);

            QString watchText = "WATCHED ✔";
            QFontMetrics wfm(wFont);
            int ww = wfm.horizontalAdvance(watchText) + 8;
            int wh = 16;
            QRect wRect(imageRect.left() + 4, imageRect.top() + 4, ww, wh);

            painter->setBrush(QColor("#a6e3a1"));
            painter->setPen(Qt::NoPen);
            painter->drawRoundedRect(wRect, 4, 4);

            painter->setPen(QColor("#11111b"));
            painter->drawText(wRect, Qt::AlignCenter, watchText);
            painter->restore();
        }
    }

    int textX = rect.x() + 8;
    int textY = rect.y() + imageH + 12;
    int textW = rect.width() - 16;

    QFont font = painter->font();
    font.setBold(true);
    font.setPointSize(8);
    painter->setFont(font);
    painter->setPen(QColor("#cdd6f4"));

    QString nameStr = info.fileName();
    QFontMetrics fm(font);
    QString elidedName = fm.elidedText(nameStr, Qt::ElideRight, textW);
    painter->drawText(QRect(textX, textY, textW, 16), Qt::AlignCenter, elidedName);

    font.setBold(false);
    font.setPointSize(7);
    painter->setFont(font);
    painter->setPen(QColor("#585b70"));

    double kb = info.size() / 1024.0;
    double mb = kb / 1024.0;
    
    bool drawLabel = true;
    QString sizeStr;
    if (info.isDir()) {
        QSettings settings("Amifiles", "Amifiles");
        drawLabel = settings.value("theater/show_folder_label", true).toBool();
        sizeStr = "Folder";
    } else {
        sizeStr = (mb >= 1.0) ? QString("%1 MB").arg(mb, 0, 'f', 1) : QString("%1 KB").arg(kb, 0, 'f', 1);
    }
    
    if (drawLabel) {
        painter->drawText(QRect(textX, textY + 16, textW, 14), Qt::AlignCenter, sizeStr);
    }

    painter->restore();
}

QSize TheaterViewDelegate::sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const {
    Q_UNUSED(index);
    if (option.rect.isValid()) {
        return option.rect.size();
    }
    return m_isCinemaMode ? QSize(140, 210) : QSize(135, 159);
}

void TheaterViewDelegate::updateEditorGeometry(QWidget* editor, const QStyleOptionViewItem& option, const QModelIndex& index) const {
    Q_UNUSED(index);
    QRect r = option.rect;
    int imageH = qMax(40, r.height() - 40);
    int textY = r.y() + imageH + 10;
    int textW = r.width() - 16;
    editor->setGeometry(r.x() + 8, textY, textW, 20);
}

void TheaterViewDelegate::startHoverAnimation(const QString& path, QWidget* view) const {
    if (m_activeHoverPath == path) return;
    
    stopHoverAnimation();
    m_activeHoverPath = path;
    m_hoverFrameIndex = 0;
    m_hoverView = view;

    if (!m_hoverTimer) {
        m_hoverTimer = new QTimer(const_cast<TheaterViewDelegate*>(this));
        connect(m_hoverTimer, &QTimer::timeout, this, [this]() {
            if (!m_activeHoverPath.isEmpty() && m_hoverFramesCache.contains(m_activeHoverPath)) {
                int count = m_hoverFramesCache[m_activeHoverPath].size();
                if (count > 0) {
                    m_hoverFrameIndex = (m_hoverFrameIndex + 1) % count;
                    if (m_hoverView) m_hoverView->update();
                }
            }
        });
    }

    if (m_hoverFramesCache.contains(path)) {
        m_hoverTimer->start(350); // 350ms frame time for nice smooth slideshow
    } else {
        extractFramesInBackground(path, view);
    }
}

void TheaterViewDelegate::stopHoverAnimation() const {
    m_activeHoverPath.clear();
    m_hoverFrameIndex = 0;
    if (m_hoverTimer) {
        m_hoverTimer->stop();
    }
}

void TheaterViewDelegate::extractFramesInBackground(const QString& path, QWidget* view) const {
    if (m_hoverLoading.value(path, false)) return;

    static const QStringList videoExts = { "mp4", "mkv", "avi", "mov", "webm", "m4v", "wmv", "flv" };
    QString targetFile = path;
    QFileInfo fi(path);
    if (fi.isDir()) {
        // Find first video file
        QDir dir(path);
        QFileInfoList list = dir.entryInfoList(QDir::Files);
        for (const QFileInfo& sub : list) {
            if (videoExts.contains(sub.suffix().toLower())) {
                targetFile = sub.absoluteFilePath();
                break;
            }
        }
        if (targetFile == path) {
            return;
        }
    } else if (!videoExts.contains(fi.suffix().toLower())) {
        return;
    }

    m_hoverLoading[path] = true;

    QString tempPrefix = QDir::temp().filePath("amifiles_h_" + QString::number(qHash(path)) + "_");
    QStringList args;
    args << "-ss" << "10"
         << "-i" << targetFile
         << "-vf" << "fps=1,scale=240:-1"
         << "-t" << "5"
         << "-y"
         << tempPrefix + "%d.jpg";

    QPointer<QWidget> safeView(view);
    QProcess* proc = new QProcess(const_cast<TheaterViewDelegate*>(this));
    connect(proc, &QProcess::errorOccurred, this, [this, path, proc](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart) {
            m_hoverLoading[path] = false;
            proc->deleteLater();
        }
    });
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, path, tempPrefix, safeView, proc]() {
        proc->deleteLater();
        
        QList<QPixmap> frames;
        for (int i = 1; i <= 5; ++i) {
            QString filePath = tempPrefix + QString::number(i) + ".jpg";
            if (QFile::exists(filePath)) {
                QPixmap p(filePath);
                if (!p.isNull()) {
                    frames.append(p);
                }
                QFile::remove(filePath);
            }
        }
        
        m_hoverLoading[path] = false;
        if (!frames.isEmpty()) {
            m_hoverFramesCache[path] = frames;
            if (m_activeHoverPath == path) {
                if (m_hoverTimer) m_hoverTimer->start(350);
                if (safeView) safeView->update();
            }
        }
    });
    proc->start("ffmpeg", args);
}
