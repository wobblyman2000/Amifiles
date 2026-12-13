#include "archivemodel.h"
#include <QProcess>
#include <QFileInfo>
#include <QUrl>
#include <QAbstractProxyModel>
#include <QRegularExpression>
#include <QDir>
#include <QFile>
#include <QStyle>
#include <QApplication>
#include <QDateTime>
#include <QDebug>

ArchiveModel::ArchiveModel(QObject* parent)
    : QAbstractTableModel(parent) {
    m_currentVirtualPath = "";
}

ArchiveModel::~ArchiveModel() {
    for (const QString& tempPath : m_tempAdfPaths.values()) {
        QFile::remove(tempPath);
    }
}

bool ArchiveModel::loadArchive(const QString& archivePath) {
    for (const QString& tempPath : m_tempAdfPaths.values()) {
        QFile::remove(tempPath);
    }
    m_tempAdfPaths.clear();

    beginResetModel();
    m_archivePath = archivePath;
    m_currentVirtualPath = "";
    m_allEntries.clear();
    m_activeEntries.clear();
    endResetModel();

    QFileInfo info(archivePath);
    if (!info.exists()) return false;

    QProcess proc;
    QString ext = info.suffix().toLower();
    
    if (ext == "zip") {
        proc.start("unzip", { "-l", archivePath });
        if (proc.waitForFinished() && proc.exitCode() == 0) {
            parseZip(QString::fromUtf8(proc.readAllStandardOutput()));
        }
    } else if (ext == "tar" || ext == "gz" || ext == "xz" || ext == "bz2" || ext == "tgz") {
        proc.start("tar", { "-tvf", archivePath });
        if (proc.waitForFinished() && proc.exitCode() == 0) {
            parseTar(QString::fromUtf8(proc.readAllStandardOutput()));
        }
    } else if (ext == "rar") {
        proc.start("unrar", { "l", archivePath });
        if (!proc.waitForFinished() || proc.exitCode() != 0) {
            proc.start("rar", { "l", archivePath });
            proc.waitForFinished();
        }
        if (proc.exitCode() == 0) {
            parseRar(QString::fromUtf8(proc.readAllStandardOutput()));
        }
    } else if (ext == "7z" || ext == "iso" || ext == "img") {
        proc.start("7z", { "l", archivePath });
        if (proc.waitForFinished() && proc.exitCode() == 0) {
            parse7z(QString::fromUtf8(proc.readAllStandardOutput()));
        }
    } else if (ext == "d64" || ext == "d71" || ext == "d81" || ext == "g64") {
        proc.start("c1541", { "-attach", archivePath, "-list" });
        if (proc.waitForFinished() && proc.exitCode() == 0) {
            parseD64(QString::fromUtf8(proc.readAllStandardOutput()));
        }
    } else if (ext == "adf") {
        proc.start("xdftool", { archivePath, "list" });
        if (proc.waitForFinished() && proc.exitCode() == 0) {
            parseAdf(QString::fromUtf8(proc.readAllStandardOutput()));
        }
    } else if (ext == "adz") {
        QString hash = QString::number(qHash(archivePath), 16);
        QString tempAdfPath = QString("/tmp/amifiles_adz_%1.adf").arg(hash);
        
        QProcess zcatProc;
        zcatProc.setStandardOutputFile(tempAdfPath);
        zcatProc.start("gzip", { "-dc", archivePath });
        if (zcatProc.waitForFinished() && zcatProc.exitCode() == 0) {
            proc.start("xdftool", { tempAdfPath, "list" });
            if (proc.waitForFinished() && proc.exitCode() == 0) {
                parseAdf(QString::fromUtf8(proc.readAllStandardOutput()));
                m_tempAdfPaths[archivePath] = tempAdfPath;
            } else {
                QFile::remove(tempAdfPath);
            }
        }
    }

    beginResetModel();
    rebuildActiveEntries();
    endResetModel();

    return !m_allEntries.isEmpty();
}

void ArchiveModel::parseZip(const QString& stdoutText) {
    QStringList lines = stdoutText.split('\n');
    bool start = false;
    for (const QString& line : lines) {
        QString trimmed = line.trimmed();
        if (trimmed.startsWith("----")) {
            start = !start;
            continue;
        }
        if (!start) continue;

        // Line format: Length  Date  Time  Name
        // e.g. "     1024  2026-07-14 10:15   dir1/file.txt"
        QStringList parts = trimmed.split(QRegularExpression("\\s+"));
        if (parts.size() < 4) continue;

        qint64 size = parts[0].toLongLong();
        QString dateStr = parts[1];
        QString timeStr = parts[2];
        
        // Reassemble name in case it contains spaces
        QString name = trimmed.section(QRegularExpression("\\s+"), 3);

        ArchiveFileEntry entry;
        entry.fullVirtualPath = QDir::cleanPath(name);
        entry.name = QFileInfo(name).fileName();
        if (entry.name.isEmpty()) {
            // It's a directory ending in '/'
            entry.name = QDir(name).dirName();
            entry.isDir = true;
        } else {
            entry.isDir = name.endsWith('/');
        }
        entry.size = size;
        entry.modified = QDateTime::fromString(dateStr + " " + timeStr, "yyyy-MM-dd hh:mm");
        if (!entry.modified.isValid()) {
            entry.modified = QFileInfo(m_archivePath).lastModified();
        }

        m_allEntries.append(entry);
    }
}

void ArchiveModel::parseTar(const QString& stdoutText) {
    QStringList lines = stdoutText.split('\n');
    for (const QString& line : lines) {
        QString trimmed = line.trimmed();
        if (trimmed.isEmpty()) continue;

        // Line format: permissions owner/group size date time name
        // e.g. "-rw-r--r-- dave/dave      2048 2026-07-14 10:16 dir1/file.txt"
        QStringList parts = trimmed.split(QRegularExpression("\\s+"));
        if (parts.size() < 6) continue;

        QString perms = parts[0];
        qint64 size = parts[2].toLongLong();
        QString dateStr = parts[3];
        QString timeStr = parts[4];
        
        QString name = trimmed.section(QRegularExpression("\\s+"), 5);

        ArchiveFileEntry entry;
        entry.fullVirtualPath = QDir::cleanPath(name);
        entry.name = QFileInfo(name).fileName();
        if (entry.name.isEmpty()) {
            entry.name = QDir(name).dirName();
            entry.isDir = true;
        } else {
            entry.isDir = perms.startsWith('d') || name.endsWith('/');
        }
        entry.size = size;
        entry.modified = QDateTime::fromString(dateStr + " " + timeStr, "yyyy-MM-dd hh:mm:ss");
        if (!entry.modified.isValid()) {
            entry.modified = QDateTime::fromString(dateStr + " " + timeStr, "yyyy-MM-dd hh:mm");
        }
        if (!entry.modified.isValid()) {
            entry.modified = QFileInfo(m_archivePath).lastModified();
        }

        m_allEntries.append(entry);
    }
}

void ArchiveModel::parseRar(const QString& stdoutText) {
    QStringList lines = stdoutText.split('\n');
    bool start = false;
    for (const QString& line : lines) {
        QString trimmed = line.trimmed();
        if (trimmed.startsWith("----")) {
            start = !start;
            continue;
        }
        if (!start) continue;

        QStringList parts = trimmed.split(QRegularExpression("\\s+"));
        if (parts.size() < 4) continue;

        // Reassemble name
        QString name = trimmed.section(QRegularExpression("\\s+"), 0, 0); // simplifed
        qint64 size = parts[1].toLongLong();

        ArchiveFileEntry entry;
        entry.fullVirtualPath = QDir::cleanPath(name);
        entry.name = QFileInfo(name).fileName();
        entry.isDir = name.endsWith('/');
        entry.size = size;
        entry.modified = QFileInfo(m_archivePath).lastModified();

        m_allEntries.append(entry);
    }
}

void ArchiveModel::parse7z(const QString& stdoutText) {
    QStringList lines = stdoutText.split('\n');
    bool start = false;
    for (const QString& line : lines) {
        QString trimmed = line.trimmed();
        if (trimmed.startsWith("-------------------")) {
            start = !start;
            continue;
        }
        if (!start) continue;

        // format: Date Time Attr Size Compressed Name
        QStringList parts = trimmed.split(QRegularExpression("\\s+"));
        if (parts.size() < 6) continue;

        QString dateStr = parts[0];
        QString timeStr = parts[1];
        QString attr = parts[2];
        qint64 size = parts[3].toLongLong();

        // Reassemble name
        QString name = trimmed.section(QRegularExpression("\\s+"), 5);

        ArchiveFileEntry entry;
        entry.fullVirtualPath = QDir::cleanPath(name);
        entry.name = QFileInfo(name).fileName();
        if (entry.name.isEmpty()) {
            entry.name = QDir(name).dirName();
            entry.isDir = true;
        } else {
            entry.isDir = attr.contains('D') || name.endsWith('/');
        }
        entry.size = size;
        entry.modified = QDateTime::fromString(dateStr + " " + timeStr, "yyyy-MM-dd hh:mm:ss");
        if (!entry.modified.isValid()) {
            entry.modified = QFileInfo(m_archivePath).lastModified();
        }

        m_allEntries.append(entry);
    }
}

void ArchiveModel::rebuildActiveEntries() {
    m_activeEntries.clear();
    QStringList addedVirtualDirs;

    for (const ArchiveFileEntry& entry : m_allEntries) {
        QString path = entry.fullVirtualPath;
        
        // Match path inside current virtual directory
        if (m_currentVirtualPath.isEmpty()) {
            // Root directory matching
            QString remaining = path;
            if (remaining.startsWith('/')) remaining = remaining.mid(1);
            
            QStringList parts = remaining.split('/');
            if (parts.isEmpty() || parts[0].isEmpty()) continue;

            if (parts.size() == 1) {
                // Direct file child
                if (entry.isDir) {
                    if (!addedVirtualDirs.contains(entry.name)) {
                        m_activeEntries.append(entry);
                        addedVirtualDirs.append(entry.name);
                    }
                } else {
                    m_activeEntries.append(entry);
                }
            } else {
                // Folder child
                QString dirName = parts[0];
                if (!addedVirtualDirs.contains(dirName)) {
                    ArchiveFileEntry dirEntry;
                    dirEntry.name = dirName;
                    dirEntry.fullVirtualPath = dirName;
                    dirEntry.isDir = true;
                    dirEntry.size = 0;
                    dirEntry.modified = entry.modified;
                    m_activeEntries.append(dirEntry);
                    addedVirtualDirs.append(dirName);
                }
            }
        } else {
            // Nested directory matching
            QString prefix = m_currentVirtualPath + "/";
            if (path.startsWith(prefix, Qt::CaseInsensitive)) {
                QString remaining = path.mid(prefix.length());
                if (remaining.startsWith('/')) remaining = remaining.mid(1);
                
                QStringList parts = remaining.split('/');
                if (parts.isEmpty() || parts[0].isEmpty()) continue;

                if (parts.size() == 1) {
                    if (entry.isDir) {
                        if (!addedVirtualDirs.contains(entry.name)) {
                            m_activeEntries.append(entry);
                            addedVirtualDirs.append(entry.name);
                        }
                    } else {
                        m_activeEntries.append(entry);
                    }
                } else {
                    QString dirName = parts[0];
                    if (!addedVirtualDirs.contains(dirName)) {
                        ArchiveFileEntry dirEntry;
                        dirEntry.name = dirName;
                        dirEntry.fullVirtualPath = m_currentVirtualPath + "/" + dirName;
                        dirEntry.isDir = true;
                        dirEntry.size = 0;
                        dirEntry.modified = entry.modified;
                        m_activeEntries.append(dirEntry);
                        addedVirtualDirs.append(dirName);
                    }
                }
            }
        }
    }

    // Sort: directories first, then alphabetically
    std::sort(m_activeEntries.begin(), m_activeEntries.end(), [](const ArchiveFileEntry& a, const ArchiveFileEntry& b) {
        if (a.isDir != b.isDir) {
            return a.isDir > b.isDir;
        }
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
}

void ArchiveModel::enterDirectory(const QString& name) {
    beginResetModel();
    if (m_currentVirtualPath.isEmpty()) {
        m_currentVirtualPath = name;
    } else {
        m_currentVirtualPath += "/" + name;
    }
    rebuildActiveEntries();
    endResetModel();
}

void ArchiveModel::navigateUp() {
    if (m_currentVirtualPath.isEmpty()) return;

    beginResetModel();
    int idx = m_currentVirtualPath.lastIndexOf('/');
    if (idx == -1) {
        m_currentVirtualPath = "";
    } else {
        m_currentVirtualPath = m_currentVirtualPath.left(idx);
    }
    rebuildActiveEntries();
    endResetModel();
}

void ArchiveModel::navigateToVirtualPath(const QString& path) {
    beginResetModel();
    m_currentVirtualPath = QDir::cleanPath(path);
    if (m_currentVirtualPath == "." || m_currentVirtualPath == "/") {
        m_currentVirtualPath = "";
    }
    rebuildActiveEntries();
    endResetModel();
}

int ArchiveModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return m_activeEntries.size();
}

int ArchiveModel::columnCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return 4;
}

QVariant ArchiveModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_activeEntries.size()) return QVariant();

    const ArchiveFileEntry& entry = m_activeEntries[index.row()];

    if (role == Qt::DisplayRole) {
        switch (index.column()) {
            case 0: return entry.name;
            case 1: {
                if (entry.isDir) return "";
                double kb = entry.size / 1024.0;
                double mb = kb / 1024.0;
                double gb = mb / 1024.0;
                if (gb >= 1.0) return QString("%1 GB").arg(gb, 0, 'f', 1);
                if (mb >= 1.0) return QString("%1 MB").arg(mb, 0, 'f', 1);
                if (kb >= 1.0) return QString("%1 KB").arg(kb, 0, 'f', 1);
                return QString("%1 B").arg(entry.size);
            }
            case 2: return entry.isDir ? "Folder" : QString("%1 File").arg(QFileInfo(entry.name).suffix().toUpper());
            case 3: return entry.modified.toString("yyyy-MM-dd hh:mm");
        }
    }

    if (role == Qt::DecorationRole && index.column() == 0) {
        QStyle* style = QApplication::style();
        if (entry.isDir) {
            return style->standardIcon(QStyle::SP_DirIcon);
        } else {
            return style->standardIcon(QStyle::SP_FileIcon);
        }
    }

    return QVariant();
}

QVariant ArchiveModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (orientation == Qt::Horizontal && role == Qt::DisplayRole) {
        switch (section) {
            case 0: return "Name";
            case 1: return "Size";
            case 2: return "Type";
            case 3: return "Date Modified";
        }
    }
    return QVariant();
}

Qt::ItemFlags ArchiveModel::flags(const QModelIndex& index) const {
    Qt::ItemFlags defaultFlags = QAbstractTableModel::flags(index);
    if (index.isValid()) {
        return defaultFlags | Qt::ItemIsDragEnabled;
    }
    return defaultFlags;
}

bool ArchiveModel::isDir(const QModelIndex& index) const {
    if (!index.isValid()) return false;
    QModelIndex srcIdx = index;
    const QAbstractItemModel* m = index.model();
    while (m && m != this) {
        if (const QAbstractProxyModel* proxy = qobject_cast<const QAbstractProxyModel*>(m)) {
            srcIdx = proxy->mapToSource(srcIdx);
            m = proxy->sourceModel();
        } else {
            break;
        }
    }
    if (m != this || !srcIdx.isValid() || srcIdx.row() < 0 || srcIdx.row() >= m_activeEntries.size()) return false;
    return m_activeEntries[srcIdx.row()].isDir;
}

QString ArchiveModel::entryPath(const QModelIndex& index) const {
    if (!index.isValid()) return "";
    QModelIndex srcIdx = index;
    const QAbstractItemModel* m = index.model();
    while (m && m != this) {
        if (const QAbstractProxyModel* proxy = qobject_cast<const QAbstractProxyModel*>(m)) {
            srcIdx = proxy->mapToSource(srcIdx);
            m = proxy->sourceModel();
        } else {
            break;
        }
    }
    if (m != this || !srcIdx.isValid() || srcIdx.row() < 0 || srcIdx.row() >= m_activeEntries.size()) return "";
    return m_activeEntries[srcIdx.row()].fullVirtualPath;
}

QString ArchiveModel::entryName(const QModelIndex& index) const {
    if (!index.isValid()) return "";
    QModelIndex srcIdx = index;
    const QAbstractItemModel* m = index.model();
    while (m && m != this) {
        if (const QAbstractProxyModel* proxy = qobject_cast<const QAbstractProxyModel*>(m)) {
            srcIdx = proxy->mapToSource(srcIdx);
            m = proxy->sourceModel();
        } else {
            break;
        }
    }
    if (m != this || !srcIdx.isValid() || srcIdx.row() < 0 || srcIdx.row() >= m_activeEntries.size()) return "";
    return m_activeEntries[srcIdx.row()].name;
}

bool ArchiveModel::extractFileToPath(const QString& virtualFilePath, const QString& localDestPath) {
    QProcess proc;
    QDir().mkpath(QFileInfo(localDestPath).absolutePath());

    QString ext = QFileInfo(m_archivePath).suffix().toLower();
    if (ext == "d64" || ext == "d71" || ext == "d81" || ext == "g64") {
        proc.start("c1541", { "-attach", m_archivePath, "-read", virtualFilePath, localDestPath });
    } else if (ext == "adf") {
        proc.start("xdftool", { m_archivePath, "read", virtualFilePath, localDestPath });
    } else if (ext == "adz") {
        QString tempAdf = m_tempAdfPaths.value(m_archivePath);
        if (!tempAdf.isEmpty() && QFile::exists(tempAdf)) {
            proc.start("xdftool", { tempAdf, "read", virtualFilePath, localDestPath });
        } else {
            return false;
        }
    } else {
        proc.setStandardOutputFile(localDestPath);
        if (ext == "zip") {
            proc.start("unzip", { "-p", m_archivePath, virtualFilePath });
        } else if (ext == "rar") {
            proc.start("unrar", { "p", "-inul", m_archivePath, virtualFilePath });
        } else if (ext == "7z" || ext == "iso" || ext == "img") {
            proc.start("7z", { "x", m_archivePath, virtualFilePath, "-so" });
        } else {
            proc.start("tar", { "-xOf", m_archivePath, virtualFilePath });
        }
    }

    return proc.waitForFinished() && proc.exitCode() == 0;
}

QString ArchiveModel::extractFile(const QString& virtualFilePath) {
    QString scratchDir = "/home/dave/.gemini/antigravity/scratch/extracted";
    QDir().mkpath(scratchDir);

    QString destPath = QDir(scratchDir).filePath(QFileInfo(virtualFilePath).fileName());

    if (extractFileToPath(virtualFilePath, destPath)) {
        return destPath;
    }
    return "";
}

static bool copyDirRecursively(const QString& src, const QString& dest) {
    QProcess proc;
    proc.start("cp", {"-r", src, dest});
    return proc.waitForFinished() && proc.exitCode() == 0;
}

bool ArchiveModel::deleteFiles(const QStringList& virtualPaths) {
    QFileInfo info(m_archivePath);
    QString ext = info.suffix().toLower();
    
    if (ext == "adf") {
        QProcess proc;
        bool ok = true;
        for (const QString& vp : virtualPaths) {
            proc.start("xdftool", { m_archivePath, "delete", vp });
            if (!proc.waitForFinished() || proc.exitCode() != 0) {
                ok = false;
            }
        }
        if (ok) {
            loadArchive(m_archivePath);
            return true;
        }
        return false;
    }

    if (ext == "d64") {
        QProcess proc;
        bool ok = true;
        for (const QString& vp : virtualPaths) {
            proc.start("c1541", { "-attach", m_archivePath, "-delete", vp });
            if (!proc.waitForFinished() || proc.exitCode() != 0) {
                ok = false;
            }
        }
        if (ok) {
            loadArchive(m_archivePath);
            return true;
        }
        return false;
    }

    if (ext == "zip") {
        QProcess proc;
        QStringList args = { "-d", m_archivePath };
        for (const QString& vp : virtualPaths) {
            args.append(vp);
            args.append(vp + "/*");
        }
        proc.start("zip", args);
        if (proc.waitForFinished() && proc.exitCode() == 0) {
            loadArchive(m_archivePath);
            return true;
        }
        return false;
    }
    
    QString compressionType;
    bool compressed = false;
    if (m_archivePath.endsWith(".tar.gz", Qt::CaseInsensitive) || m_archivePath.endsWith(".tgz", Qt::CaseInsensitive)) {
        compressed = true;
        compressionType = "gzip";
    } else if (m_archivePath.endsWith(".tar.xz", Qt::CaseInsensitive)) {
        compressed = true;
        compressionType = "xz";
    } else if (m_archivePath.endsWith(".tar.bz2", Qt::CaseInsensitive)) {
        compressed = true;
        compressionType = "bzip2";
    }
    
    bool tarFormat = m_archivePath.endsWith(".tar", Qt::CaseInsensitive) ||
                     m_archivePath.endsWith(".tar.gz", Qt::CaseInsensitive) ||
                     m_archivePath.endsWith(".tgz", Qt::CaseInsensitive) ||
                     m_archivePath.endsWith(".tar.xz", Qt::CaseInsensitive) ||
                     m_archivePath.endsWith(".tar.bz2", Qt::CaseInsensitive);
    if (!tarFormat) return false;

    QString tempTarPath = m_archivePath + ".temp_uncompressed.tar";
    if (compressed) {
        QProcess decompressProc;
        decompressProc.setStandardOutputFile(tempTarPath);
        if (compressionType == "gzip") {
            decompressProc.start("gzip", {"-dc", m_archivePath});
        } else if (compressionType == "xz") {
            decompressProc.start("xz", {"-dc", m_archivePath});
        } else if (compressionType == "bzip2") {
            decompressProc.start("bzip2", {"-dc", m_archivePath});
        }
        if (!decompressProc.waitForFinished(-1) || decompressProc.exitStatus() != QProcess::NormalExit || decompressProc.exitCode() != 0) {
            QFile::remove(tempTarPath);
            return false;
        }
    } else {
        QFile::remove(tempTarPath);
        if (!QFile::copy(m_archivePath, tempTarPath)) return false;
    }
    
    QProcess deleteProc;
    QStringList tarArgs = { "--delete", "-f", tempTarPath, "--" };
    tarArgs.append(virtualPaths);
    deleteProc.start("tar", tarArgs);
    if (!deleteProc.waitForFinished(-1) || deleteProc.exitStatus() != QProcess::NormalExit || deleteProc.exitCode() != 0) {
        QFile::remove(tempTarPath);
        return false;
    }
    
    QString tempOutPath = m_archivePath + ".tmp_replace";
    QFile::remove(tempOutPath);
    if (compressed) {
        QProcess compressProc;
        compressProc.setStandardOutputFile(tempOutPath);
        if (compressionType == "gzip") {
            compressProc.start("gzip", {"-c", tempTarPath});
        } else if (compressionType == "xz") {
            compressProc.start("xz", {"-c", tempTarPath});
        } else if (compressionType == "bzip2") {
            compressProc.start("bzip2", {"-c", tempTarPath});
        }
        bool ok = compressProc.waitForFinished(-1) && compressProc.exitStatus() == QProcess::NormalExit && compressProc.exitCode() == 0;
        QFile::remove(tempTarPath);
        if (ok) {
            QFile::remove(m_archivePath);
            if (QFile::rename(tempOutPath, m_archivePath)) {
                loadArchive(m_archivePath);
                return true;
            }
        }
        QFile::remove(tempOutPath);
        return false;
    } else {
        QFile::remove(m_archivePath);
        bool ok = QFile::rename(tempTarPath, m_archivePath);
        if (!ok) {
            ok = QFile::copy(tempTarPath, m_archivePath);
            QFile::remove(tempTarPath);
        }
        if (ok) {
            loadArchive(m_archivePath);
            return true;
        }
        return false;
    }
}

bool ArchiveModel::addFiles(const QStringList& localPaths) {
    if (localPaths.isEmpty()) return false;
    
    QFileInfo info(m_archivePath);
    QString ext = info.suffix().toLower();

    if (ext == "adf") {
        QProcess proc;
        bool ok = true;
        for (const QString& lp : localPaths) {
            QFileInfo lInfo(lp);
            QString destVirtualPath = m_currentVirtualPath.isEmpty() ? lInfo.fileName() : m_currentVirtualPath + "/" + lInfo.fileName();
            // Delete first to overwrite if it already exists, preventing FSError: Name already exists
            proc.start("xdftool", { m_archivePath, "delete", destVirtualPath });
            proc.waitForFinished();

            proc.start("xdftool", { m_archivePath, "write", lp, destVirtualPath });
            if (!proc.waitForFinished() || proc.exitCode() != 0) {
                ok = false;
            }
        }
        if (ok) {
            loadArchive(m_archivePath);
            return true;
        }
        return false;
    }

    if (ext == "d64") {
        QProcess proc;
        bool ok = true;
        for (const QString& lp : localPaths) {
            QFileInfo lInfo(lp);
            proc.start("c1541", { "-attach", m_archivePath, "-write", lp, lInfo.fileName().toUpper() });
            if (!proc.waitForFinished() || proc.exitCode() != 0) {
                ok = false;
            }
        }
        if (ok) {
            loadArchive(m_archivePath);
            return true;
        }
        return false;
    }
    
    QString tempAddDir = "/home/dave/cpp_projects/Amifiles/build/tmp_archive_add";
    QDir(tempAddDir).removeRecursively();
    QDir().mkpath(tempAddDir);
    
    QString targetSubdir = tempAddDir;
    if (!m_currentVirtualPath.isEmpty()) {
        targetSubdir = tempAddDir + "/" + m_currentVirtualPath;
        QDir().mkpath(targetSubdir);
    }
    
    QStringList relativePathsToZip;
    for (const QString& lp : localPaths) {
        QFileInfo lInfo(lp);
        QString destPath = targetSubdir + "/" + lInfo.fileName();
        if (lInfo.isDir()) {
            copyDirRecursively(lp, destPath);
        } else {
            QFile::copy(lp, destPath);
        }
        
        if (m_currentVirtualPath.isEmpty()) {
            relativePathsToZip.append(lInfo.fileName());
        }
    }
    
    if (!m_currentVirtualPath.isEmpty()) {
        QString firstSeg = m_currentVirtualPath.split('/').first();
        relativePathsToZip.append(firstSeg);
    }
    
    if (ext == "zip") {
        QProcess proc;
        proc.setWorkingDirectory(tempAddDir);
        QStringList args = { "-u", "-r", m_archivePath };
        args.append(relativePathsToZip);
        proc.start("zip", args);
        bool ok = proc.waitForFinished() && proc.exitCode() == 0;
        QDir(tempAddDir).removeRecursively();
        if (ok) {
            loadArchive(m_archivePath);
            return true;
        }
        return false;
    }
    
    QString compressionType;
    bool compressed = false;
    if (m_archivePath.endsWith(".tar.gz", Qt::CaseInsensitive) || m_archivePath.endsWith(".tgz", Qt::CaseInsensitive)) {
        compressed = true;
        compressionType = "gzip";
    } else if (m_archivePath.endsWith(".tar.xz", Qt::CaseInsensitive)) {
        compressed = true;
        compressionType = "xz";
    } else if (m_archivePath.endsWith(".tar.bz2", Qt::CaseInsensitive)) {
        compressed = true;
        compressionType = "bzip2";
    }
    
    bool tarFormat = m_archivePath.endsWith(".tar", Qt::CaseInsensitive) ||
                     m_archivePath.endsWith(".tar.gz", Qt::CaseInsensitive) ||
                     m_archivePath.endsWith(".tgz", Qt::CaseInsensitive) ||
                     m_archivePath.endsWith(".tar.xz", Qt::CaseInsensitive) ||
                     m_archivePath.endsWith(".tar.bz2", Qt::CaseInsensitive);
    if (!tarFormat) {
        QDir(tempAddDir).removeRecursively();
        return false;
    }

    QString tempTarPath = m_archivePath + ".temp_uncompressed.tar";
    if (compressed) {
        QProcess decompressProc;
        decompressProc.setStandardOutputFile(tempTarPath);
        if (compressionType == "gzip") {
            decompressProc.start("gzip", {"-dc", m_archivePath});
        } else if (compressionType == "xz") {
            decompressProc.start("xz", {"-dc", m_archivePath});
        } else if (compressionType == "bzip2") {
            decompressProc.start("bzip2", {"-dc", m_archivePath});
        }
        if (!decompressProc.waitForFinished(-1) || decompressProc.exitStatus() != QProcess::NormalExit || decompressProc.exitCode() != 0) {
            QFile::remove(tempTarPath);
            QDir(tempAddDir).removeRecursively();
            return false;
        }
    } else {
        QFile::remove(tempTarPath);
        if (!QFile::copy(m_archivePath, tempTarPath)) {
            QDir(tempAddDir).removeRecursively();
            return false;
        }
    }
    
    QProcess addProc;
    addProc.setWorkingDirectory(tempAddDir);
    QStringList tarArgs = { "-rf", tempTarPath, "--" };
    tarArgs.append(relativePathsToZip);
    addProc.start("tar", tarArgs);
    if (!addProc.waitForFinished(-1) || addProc.exitStatus() != QProcess::NormalExit || addProc.exitCode() != 0) {
        QFile::remove(tempTarPath);
        QDir(tempAddDir).removeRecursively();
        return false;
    }
    
    QString tempOutPath = m_archivePath + ".tmp_replace";
    QFile::remove(tempOutPath);
    if (compressed) {
        QProcess compressProc;
        compressProc.setStandardOutputFile(tempOutPath);
        if (compressionType == "gzip") {
            compressProc.start("gzip", {"-c", tempTarPath});
        } else if (compressionType == "xz") {
            compressProc.start("xz", {"-c", tempTarPath});
        } else if (compressionType == "bzip2") {
            compressProc.start("bzip2", {"-c", tempTarPath});
        }
        bool ok = compressProc.waitForFinished(-1) && compressProc.exitStatus() == QProcess::NormalExit && compressProc.exitCode() == 0;
        QFile::remove(tempTarPath);
        QDir(tempAddDir).removeRecursively();
        if (ok) {
            QFile::remove(m_archivePath);
            if (QFile::rename(tempOutPath, m_archivePath)) {
                loadArchive(m_archivePath);
                return true;
            }
        }
        QFile::remove(tempOutPath);
        return false;
    } else {
        QFile::remove(m_archivePath);
        bool ok = QFile::rename(tempTarPath, m_archivePath);
        if (!ok) {
            ok = QFile::copy(tempTarPath, m_archivePath);
            QFile::remove(tempTarPath);
        }
        QDir(tempAddDir).removeRecursively();
        if (ok) {
            loadArchive(m_archivePath);
            return true;
        }
        return false;
    }
}

void ArchiveModel::parseD64(const QString& stdoutText) {
    QStringList lines = stdoutText.split('\n');
    for (const QString& line : lines) {
        QString trimmed = line.trimmed();
        if (trimmed.isEmpty()) continue;

        int firstQuote = trimmed.indexOf('"');
        int lastQuote = trimmed.lastIndexOf('"');
        if (firstQuote != -1 && lastQuote > firstQuote) {
            QString name = trimmed.mid(firstQuote + 1, lastQuote - firstQuote - 1).trimmed();
            QString beforeQuote = trimmed.left(firstQuote).trimmed();
            qint64 size = beforeQuote.toLongLong() * 256;

            ArchiveFileEntry entry;
            entry.name = name;
            entry.fullVirtualPath = name;
            entry.size = size;
            entry.isDir = false;
            entry.modified = QFileInfo(m_archivePath).lastModified();
            m_allEntries.append(entry);
        }
    }
}

void ArchiveModel::parseAdf(const QString& stdoutText) {
    QStringList lines = stdoutText.split('\n');
    QStringList pathStack;
    for (const QString& line : lines) {
        QString trimmed = line.trimmed();
        if (trimmed.isEmpty()) continue;

        if (trimmed.contains("VOLUME") || trimmed.startsWith("sum:") || trimmed.startsWith("data:") || trimmed.startsWith("fs:")) {
            continue;
        }

        int leadingSpaces = 0;
        while (leadingSpaces < line.length() && line[leadingSpaces] == ' ') {
            leadingSpaces++;
        }

        // xdftool uses 2 spaces indentation per subdirectory level
        int depth = leadingSpaces / 2;
        while (pathStack.size() > depth - 1 && !pathStack.isEmpty()) {
            pathStack.removeLast();
        }

        QStringList parts = trimmed.split(QRegularExpression("\\s+"));
        if (parts.size() < 2) continue;

        QString name = parts[0];
        bool isDirectory = (parts[1] == "DIR");
        qint64 size = 0;
        if (!isDirectory) {
            size = parts[1].toLongLong();
        }

        QString fullPath;
        if (pathStack.isEmpty()) {
            fullPath = name;
        } else {
            fullPath = pathStack.join("/") + "/" + name;
        }

        ArchiveFileEntry entry;
        entry.name = name;
        entry.fullVirtualPath = fullPath;
        entry.size = size;
        entry.isDir = isDirectory;
        entry.modified = QFileInfo(m_archivePath).lastModified();
        m_allEntries.append(entry);

        if (isDirectory) {
            pathStack.append(name);
        }
    }
}

bool ArchiveModel::createDirectory(const QString& name) {
    if (name.isEmpty()) return false;
    
    QFileInfo info(m_archivePath);
    QString ext = info.suffix().toLower();

    if (ext == "adf") {
        QProcess proc;
        QString destVirtualPath = m_currentVirtualPath.isEmpty() ? name : m_currentVirtualPath + "/" + name;
        proc.start("xdftool", { m_archivePath, "makedir", destVirtualPath });
        if (proc.waitForFinished() && proc.exitCode() == 0) {
            loadArchive(m_archivePath);
            return true;
        }
        return false;
    }

    if (ext == "d64") {
        // D64 does not support nested directories
        return false;
    }

    QString tempAddDir = "/home/dave/cpp_projects/Amifiles/build/tmp_archive_add";
    QDir(tempAddDir).removeRecursively();
    QDir().mkpath(tempAddDir);
    
    QString targetSubdir = tempAddDir;
    if (!m_currentVirtualPath.isEmpty()) {
        targetSubdir = tempAddDir + "/" + m_currentVirtualPath;
        QDir().mkpath(targetSubdir);
    }
    QString newDirFullPath = targetSubdir + "/" + name;
    QDir().mkpath(newDirFullPath);
    
    QStringList relativePathsToZip;
    if (m_currentVirtualPath.isEmpty()) {
        relativePathsToZip.append(name);
    } else {
        QString firstSeg = m_currentVirtualPath.split('/').first();
        relativePathsToZip.append(firstSeg);
    }

    if (ext == "zip") {
        QProcess proc;
        proc.setWorkingDirectory(tempAddDir);
        QStringList args = { "-u", "-r", m_archivePath };
        args.append(relativePathsToZip);
        proc.start("zip", args);
        bool ok = proc.waitForFinished() && proc.exitCode() == 0;
        QDir(tempAddDir).removeRecursively();
        if (ok) {
            loadArchive(m_archivePath);
            return true;
        }
        return false;
    }

    // Tar formats (tar, tar.gz, tar.xz, tar.bz2, tgz)
    bool tarFormat = (ext == "tar" || ext == "tgz" || m_archivePath.endsWith(".tar.gz", Qt::CaseInsensitive) || 
                      m_archivePath.endsWith(".tar.xz", Qt::CaseInsensitive) || m_archivePath.endsWith(".tar.bz2", Qt::CaseInsensitive));
    if (tarFormat) {
        QString compressionType;
        bool compressed = false;
        if (m_archivePath.endsWith(".tar.gz", Qt::CaseInsensitive) || m_archivePath.endsWith(".tgz", Qt::CaseInsensitive)) {
            compressed = true;
            compressionType = "gzip";
        } else if (m_archivePath.endsWith(".tar.xz", Qt::CaseInsensitive)) {
            compressed = true;
            compressionType = "xz";
        } else if (m_archivePath.endsWith(".tar.bz2", Qt::CaseInsensitive)) {
            compressed = true;
            compressionType = "bzip2";
        }
        
        QString tempTarPath = m_archivePath + ".temp_uncompressed.tar";
        if (compressed) {
            QProcess decompressProc;
            decompressProc.setStandardOutputFile(tempTarPath);
            if (compressionType == "gzip") {
                decompressProc.start("gzip", {"-dc", m_archivePath});
            } else if (compressionType == "xz") {
                decompressProc.start("xz", {"-dc", m_archivePath});
            } else if (compressionType == "bzip2") {
                decompressProc.start("bzip2", {"-dc", m_archivePath});
            }
            if (!decompressProc.waitForFinished(-1) || decompressProc.exitStatus() != QProcess::NormalExit || decompressProc.exitCode() != 0) {
                QFile::remove(tempTarPath);
                QDir(tempAddDir).removeRecursively();
                return false;
            }
        } else {
            QFile::remove(tempTarPath);
            if (!QFile::copy(m_archivePath, tempTarPath)) {
                QDir(tempAddDir).removeRecursively();
                return false;
            }
        }
        
        QProcess addProc;
        addProc.setWorkingDirectory(tempAddDir);
        QStringList tarArgs = { "-rf", tempTarPath, "--" };
        tarArgs.append(relativePathsToZip);
        addProc.start("tar", tarArgs);
        if (!addProc.waitForFinished(-1) || addProc.exitStatus() != QProcess::NormalExit || addProc.exitCode() != 0) {
            QFile::remove(tempTarPath);
            QDir(tempAddDir).removeRecursively();
            return false;
        }
        
        QString tempOutPath = m_archivePath + ".tmp_replace";
        QFile::remove(tempOutPath);
        if (compressed) {
            QProcess compressProc;
            compressProc.setStandardOutputFile(tempOutPath);
            if (compressionType == "gzip") {
                compressProc.start("gzip", {"-c", tempTarPath});
            } else if (compressionType == "xz") {
                compressProc.start("xz", {"-c", tempTarPath});
            } else if (compressionType == "bzip2") {
                compressProc.start("bzip2", {"-c", tempTarPath});
            }
            bool ok = compressProc.waitForFinished(-1) && compressProc.exitStatus() == QProcess::NormalExit && compressProc.exitCode() == 0;
            QFile::remove(tempTarPath);
            QDir(tempAddDir).removeRecursively();
            if (ok) {
                QFile::remove(m_archivePath);
                if (QFile::rename(tempOutPath, m_archivePath)) {
                    loadArchive(m_archivePath);
                    return true;
                }
            }
            QFile::remove(tempOutPath);
            return false;
        } else {
            QFile::remove(m_archivePath);
            bool ok = QFile::rename(tempTarPath, m_archivePath);
            if (!ok) {
                ok = QFile::copy(tempTarPath, m_archivePath);
                QFile::remove(tempTarPath);
            }
            QDir(tempAddDir).removeRecursively();
            if (ok) {
                loadArchive(m_archivePath);
                return true;
            }
            return false;
        }
    }

    return false;
}

QString ArchiveModel::extractDirRecursively(const QString& virtualDirPath) {
    QString scratchDir = QDir::cleanPath(QDir::temp().filePath("amifiles_extracted"));
    QDir().mkpath(scratchDir);
    const QString scratchPrefix = scratchDir + "/";

    QFileInfo dirInfo(virtualDirPath);
    QString dirName = dirInfo.fileName();
    if (dirName.isEmpty() || dirName == "." || dirName == "..") return "";
    
    QString prefix = virtualDirPath + "/";
    QString parentVirtualPath;
    int lastSlash = virtualDirPath.lastIndexOf('/');
    if (lastSlash != -1) {
        parentVirtualPath = virtualDirPath.left(lastSlash);
    }
    
    QString localRootDir = QDir::cleanPath(QDir(scratchDir).filePath(dirName));
    if (!localRootDir.startsWith(scratchPrefix)) return "";
    QDir().mkpath(localRootDir);
    
    for (const ArchiveFileEntry& entry : m_allEntries) {
        if (entry.fullVirtualPath == virtualDirPath || entry.fullVirtualPath.startsWith(prefix)) {
            QString relativePath = entry.fullVirtualPath;
            if (!parentVirtualPath.isEmpty()) {
                relativePath = entry.fullVirtualPath.mid(parentVirtualPath.length() + 1);
            }
            if (QDir::isAbsolutePath(relativePath)) continue;
            QString localDest = QDir::cleanPath(QDir(scratchDir).filePath(relativePath));
            if (!localDest.startsWith(scratchPrefix)) continue; // Zip Slip guard
            
            if (entry.isDir) {
                QDir().mkpath(localDest);
            } else {
                extractFileToPath(entry.fullVirtualPath, localDest);
            }
        }
    }
    return localRootDir;
}

QMimeData* ArchiveModel::mimeData(const QModelIndexList& indexes) const {
    QMimeData* mime = new QMimeData();
    QList<QUrl> urls;
    for (const QModelIndex& index : indexes) {
        QModelIndex srcIdx = index;
        const QAbstractItemModel* m = index.model();
        while (m && m != this) {
            if (const QAbstractProxyModel* proxy = qobject_cast<const QAbstractProxyModel*>(m)) {
                srcIdx = proxy->mapToSource(srcIdx);
                m = proxy->sourceModel();
            } else {
                break;
            }
        }
        if (m == this && srcIdx.column() == 0 && srcIdx.isValid()) {
            QString vPath = entryPath(srcIdx);
            if (!isDir(srcIdx)) {
                QString tempPath = const_cast<ArchiveModel*>(this)->extractFile(vPath);
                if (!tempPath.isEmpty()) {
                    urls.append(QUrl::fromLocalFile(tempPath));
                }
            } else {
                QString tempDirPath = const_cast<ArchiveModel*>(this)->extractDirRecursively(vPath);
                if (!tempDirPath.isEmpty()) {
                    urls.append(QUrl::fromLocalFile(tempDirPath));
                }
            }
        }
    }
    if (!urls.isEmpty()) {
        mime->setUrls(urls);
    }
    return mime;
}

QStringList ArchiveModel::mimeTypes() const {
    QStringList types;
    types << "text/uri-list";
    return types;
}

Qt::DropActions ArchiveModel::supportedDragActions() const {
    return Qt::CopyAction;
}
