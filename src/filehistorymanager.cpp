#include "filehistorymanager.h"
#include <QDirIterator>
#include <QDebug>

FileHistoryManager& FileHistoryManager::instance() {
    static FileHistoryManager inst;
    return inst;
}

QString FileHistoryManager::getHistoryDir(const QString& filePath) const {
    QFileInfo fi(filePath);
    QString dir = fi.absolutePath();
    return QDir(dir).filePath(".amifiles_history");
}

bool FileHistoryManager::createSnapshot(const QString& filePath) {
    if (!QFile::exists(filePath)) return false;

    QFileInfo fi(filePath);
    QString histDir = getHistoryDir(filePath);
    if (!QDir().mkpath(histDir)) return false;
    QString timestamp = QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss_zzz");
    QString snapName = QString("%1_%2.bak").arg(fi.fileName()).arg(timestamp);
    QString snapPath = QDir(histDir).filePath(snapName);

    return QFile::copy(filePath, snapPath);
}

QList<RevisionSnapshot> FileHistoryManager::getRevisions(const QString& filePath) const {
    QList<RevisionSnapshot> list;
    if (filePath.isEmpty()) return list;

    QFileInfo fi(filePath);
    QString histDir = getHistoryDir(filePath);
    QDir dir(histDir);
    if (!dir.exists()) return list;
    QString prefix = fi.fileName() + "_";

    QFileInfoList entries = dir.entryInfoList({"*.bak"}, QDir::Files, QDir::Time);

    for (const QFileInfo& entry : entries) {
        if (!entry.fileName().startsWith(prefix)) continue;
        RevisionSnapshot snap;
        snap.snapshotPath = entry.absoluteFilePath();
        snap.timestamp = entry.lastModified();
        snap.size = entry.size();
        list.append(snap);
    }

    return list;
}

bool FileHistoryManager::restoreRevision(const QString& filePath, const QString& snapshotPath) {
    if (!QFile::exists(snapshotPath)) return false;
    if (QFileInfo(filePath).canonicalFilePath() == QFileInfo(snapshotPath).canonicalFilePath()) return true;

    // Create a backup of current before restoring
    if (QFile::exists(filePath) && !createSnapshot(filePath)) {
        return false;
    }

    QString tmpPath = filePath + ".amifiles_restore_tmp";
    QFile::remove(tmpPath);
    if (!QFile::copy(snapshotPath, tmpPath)) {
        QFile::remove(tmpPath);
        return false;
    }
    if (QFile::exists(filePath)) {
        QFile::remove(filePath);
    }
    if (!QFile::rename(tmpPath, filePath)) {
        QFile::remove(tmpPath);
        return false;
    }
    return true;
}
