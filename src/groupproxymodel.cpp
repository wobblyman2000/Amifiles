#include "groupproxymodel.h"
#include "tagmanager.h"
#include "metadataextractor.h"
#include "flatmodel.h"
#include "filepanel.h"
#include <QFileInfo>
#include <QFont>
#include <QColor>
#include <QFileSystemModel>
#include <QDebug>

GroupProxyModel::GroupProxyModel(QObject* parent) : QAbstractProxyModel(parent) {}

void GroupProxyModel::setSourceModel(QAbstractItemModel* sourceModel) {
    if (this->sourceModel()) {
        disconnect(this->sourceModel(), &QAbstractItemModel::modelReset, this, &GroupProxyModel::rebuildGroups);
        disconnect(this->sourceModel(), &QAbstractItemModel::layoutChanged, this, &GroupProxyModel::rebuildGroups);
        disconnect(this->sourceModel(), &QAbstractItemModel::dataChanged, this, &GroupProxyModel::onSourceDataChanged);
        disconnect(this->sourceModel(), &QAbstractItemModel::rowsInserted, this, &GroupProxyModel::rebuildGroups);
        disconnect(this->sourceModel(), &QAbstractItemModel::rowsRemoved, this, &GroupProxyModel::rebuildGroups);
    }
    
    QAbstractProxyModel::setSourceModel(sourceModel);
    
    if (this->sourceModel()) {
        connect(this->sourceModel(), &QAbstractItemModel::modelReset, this, &GroupProxyModel::rebuildGroups);
        connect(this->sourceModel(), &QAbstractItemModel::layoutChanged, this, &GroupProxyModel::rebuildGroups);
        connect(this->sourceModel(), &QAbstractItemModel::dataChanged, this, &GroupProxyModel::onSourceDataChanged);
        connect(this->sourceModel(), &QAbstractItemModel::rowsInserted, this, &GroupProxyModel::rebuildGroups);
        connect(this->sourceModel(), &QAbstractItemModel::rowsRemoved, this, &GroupProxyModel::rebuildGroups);
    }
    rebuildGroups();
}

void GroupProxyModel::setGrouping(bool active, const QString& type, const QString& customKey) {
    if (m_groupingActive != active || m_groupType != type || m_customKey != customKey) {
        m_groupingActive = active;
        m_groupType = type;
        m_customKey = customKey;
        rebuildGroups();
    }
}

void GroupProxyModel::rebuildGroups() {
    if (m_isRebuilding) return;
    m_isRebuilding = true;

    beginResetModel();
    m_groups.clear();
    m_groupMap.clear();

    if (!m_groupingActive || !sourceModel()) {
        endResetModel();
        m_isRebuilding = false;
        return;
    }

    QModelIndex sourceRootIndex;
    if (QWidget* p = qobject_cast<QWidget*>(QObject::parent())) {
        if (FilePanel* fp = qobject_cast<FilePanel*>(p)) {
            QString currentPath = fp->currentPath();
            if (FileFilterProxyModel* ffm = qobject_cast<FileFilterProxyModel*>(sourceModel())) {
                if (QFileSystemModel* fsm = qobject_cast<QFileSystemModel*>(ffm->sourceModel())) {
                    QModelIndex fileIndex = fsm->index(currentPath);
                    sourceRootIndex = ffm->mapFromSource(fileIndex);
                }
            }
        }
    }

    int sourceRows = sourceModel()->rowCount(sourceRootIndex);
    for (int r = 0; r < sourceRows; ++r) {
        QModelIndex sourceIdx = sourceModel()->index(r, 0, sourceRootIndex);
        if (!sourceIdx.isValid()) continue;

        QString groupVal = getGroupValue(sourceIdx);
        if (groupVal.isEmpty()) groupVal = "Unassigned / Other";

        if (!m_groups.contains(groupVal)) {
            m_groups.append(groupVal);
        }
        m_groupMap[groupVal].append(sourceIdx);
    }
    endResetModel();
    m_isRebuilding = false;
}

QString GroupProxyModel::getGroupValue(const QModelIndex& sourceIndex) const {
    if (!sourceIndex.isValid() || !sourceModel()) return "";
    
    QString filePath;
    if (QAbstractProxyModel* pm = qobject_cast<QAbstractProxyModel*>(sourceModel())) {
        QModelIndex srcIndex = pm->mapToSource(sourceIndex);
        QAbstractItemModel* srcModel = pm->sourceModel();
        if (QFileSystemModel* fsm = qobject_cast<QFileSystemModel*>(srcModel)) {
            filePath = fsm->filePath(srcIndex);
        } else if (FlatFileSystemModel* ffsm = qobject_cast<FlatFileSystemModel*>(srcModel)) {
            filePath = ffsm->filePath(srcIndex);
        }
    }
    if (filePath.isEmpty()) {
        if (QFileSystemModel* fsm = qobject_cast<QFileSystemModel*>(sourceModel())) {
            filePath = fsm->filePath(sourceIndex);
        }
    }
    
    if (m_groupType == "Artist") {
        QString artistStr;
        for (int c = 4; c < sourceModel()->columnCount(); ++c) {
            QString header = sourceModel()->headerData(c, Qt::Horizontal).toString();
            if (header == "Artist") {
                QModelIndex idx = sourceModel()->index(sourceIndex.row(), c, sourceIndex.parent());
                artistStr = sourceModel()->data(idx).toString();
                break;
            }
        }
        if (artistStr.isEmpty() && !filePath.isEmpty()) {
            artistStr = MetadataExtractor::extract(filePath).artist;
        }
        if (artistStr.isEmpty()) return "Unassigned Artist";
        return artistStr;
    } else if (m_groupType == "Album") {
        QString albumStr;
        for (int c = 4; c < sourceModel()->columnCount(); ++c) {
            QString header = sourceModel()->headerData(c, Qt::Horizontal).toString();
            if (header == "Album") {
                QModelIndex idx = sourceModel()->index(sourceIndex.row(), c, sourceIndex.parent());
                albumStr = sourceModel()->data(idx).toString();
                break;
            }
        }
        if (albumStr.isEmpty() && !filePath.isEmpty()) {
            albumStr = MetadataExtractor::extract(filePath).album;
        }
        if (albumStr.isEmpty()) return "Unassigned Album";
        return albumStr;
    } else if (m_groupType == "Genre") {
        QString genreStr;
        for (int c = 4; c < sourceModel()->columnCount(); ++c) {
            QString header = sourceModel()->headerData(c, Qt::Horizontal).toString();
            if (header == "Genre") {
                QModelIndex idx = sourceModel()->index(sourceIndex.row(), c, sourceIndex.parent());
                genreStr = sourceModel()->data(idx).toString();
                break;
            }
        }
        if (genreStr.isEmpty() && !filePath.isEmpty()) {
            genreStr = MetadataExtractor::extract(filePath).genre;
        }
        if (genreStr.isEmpty()) return "Unassigned Genre";
        return genreStr;
    } else if (m_groupType == "Year") {
        QString yearStr;
        for (int c = 4; c < sourceModel()->columnCount(); ++c) {
            QString header = sourceModel()->headerData(c, Qt::Horizontal).toString();
            if (header == "Year") {
                QModelIndex idx = sourceModel()->index(sourceIndex.row(), c, sourceIndex.parent());
                yearStr = sourceModel()->data(idx).toString();
                break;
            }
        }
        if (yearStr.isEmpty() && !filePath.isEmpty()) {
            yearStr = MetadataExtractor::extract(filePath).year;
        }
        if (yearStr.isEmpty()) return "Unknown Year";
        return yearStr;
    } else if (m_groupType == "Decade") {
        QString yearStr;
        for (int c = 4; c < sourceModel()->columnCount(); ++c) {
            QString header = sourceModel()->headerData(c, Qt::Horizontal).toString();
            if (header == "Year") {
                QModelIndex idx = sourceModel()->index(sourceIndex.row(), c, sourceIndex.parent());
                yearStr = sourceModel()->data(idx).toString();
                break;
            }
        }
        if (yearStr.isEmpty() && !filePath.isEmpty()) {
            yearStr = MetadataExtractor::extract(filePath).year;
        }
        if (!yearStr.isEmpty()) {
            int year = yearStr.toInt();
            if (year > 1800 && year < 2100) {
                int decade = (year / 10) * 10;
                return QString("%1s").arg(decade);
            }
        }
        return "Unknown Decade";
    } else if (m_groupType == "Rating") {
        int r = TagManager::instance().getFileRating(filePath);
        r = qBound(0, r, 5);
        if (r <= 0) return "No Rating";
        return QString(r, QChar(0x2605)) + QString(5 - r, QChar(0x2606));
    } else if (m_groupType == "Type") {
        QFileInfo info(filePath);
        if (info.isDir()) return "Directories";
        return info.suffix().toUpper() + " Files";
    } else if (m_groupType == "CustomText" && !m_customKey.isEmpty()) {
        return TagManager::instance().getCustomAttribute(filePath, m_customKey);
    }
    
    return "";
}

QModelIndex GroupProxyModel::mapToSource(const QModelIndex& proxyIndex) const {
    if (!m_groupingActive || !proxyIndex.isValid() || !sourceModel()) {
        return QModelIndex();
    }

    quintptr id = proxyIndex.internalId();
    quintptr groupPart = id >> 32;
    if (groupPart == 0) {
        return QModelIndex();
    }

    int groupIdx = static_cast<int>(groupPart - 1);
    int childRow = static_cast<int>((id & 0xFFFFFFFFULL) - 1);

    if (groupIdx >= 0 && groupIdx < m_groups.size()) {
        QString groupName = m_groups[groupIdx];
        const QList<QPersistentModelIndex>& list = m_groupMap[groupName];
        if (childRow >= 0 && childRow < list.size()) {
            const QPersistentModelIndex& sourceIdx = list[childRow];
            if (!sourceIdx.isValid()) return QModelIndex();
            return sourceModel()->index(sourceIdx.row(), proxyIndex.column(), sourceIdx.parent());
        }
    }
    return QModelIndex();
}

QModelIndex GroupProxyModel::mapFromSource(const QModelIndex& sourceIndex) const {
    if (!m_groupingActive || !sourceIndex.isValid() || !sourceModel()) return QModelIndex();

    for (int g = 0; g < m_groups.size(); ++g) {
        QString gName = m_groups[g];
        const QList<QPersistentModelIndex>& list = m_groupMap[gName];
        for (int r = 0; r < list.size(); ++r) {
            if (list[r].isValid() && list[r].row() == sourceIndex.row() && list[r].parent() == sourceIndex.parent()) {
                quintptr id = (static_cast<quintptr>(g + 1) << 32) | static_cast<quintptr>(r + 1);
                return createIndex(r, sourceIndex.column(), id);
            }
        }
    }
    return QModelIndex();
}

QModelIndex GroupProxyModel::index(int row, int column, const QModelIndex& parent) const {
    if (!m_groupingActive || !sourceModel()) {
        return QModelIndex();
    }
    if (column < 0 || column >= columnCount(parent)) {
        return QModelIndex();
    }

    if (!parent.isValid()) {
        if (row >= 0 && row < m_groups.size()) {
            return createIndex(row, column, static_cast<quintptr>(row + 1));
        }
        return QModelIndex();
    }

    quintptr pid = parent.internalId();
    if ((pid >> 32) == 0 && pid > 0) {
        int groupIdx = static_cast<int>(pid - 1);
        if (groupIdx >= 0 && groupIdx < m_groups.size()) {
            QString groupName = m_groups[groupIdx];
            int childCount = m_groupMap[groupName].size();
            if (row >= 0 && row < childCount) {
                quintptr id = (static_cast<quintptr>(groupIdx + 1) << 32) | static_cast<quintptr>(row + 1);
                return createIndex(row, column, id);
            }
        }
    }
    return QModelIndex();
}

QModelIndex GroupProxyModel::parent(const QModelIndex& child) const {
    if (!m_groupingActive || !sourceModel() || !child.isValid()) {
        return QModelIndex();
    }

    quintptr id = child.internalId();
    quintptr groupPart = id >> 32;
    if (groupPart == 0 && id > 0) {
        return QModelIndex();
    }

    int groupIdx = static_cast<int>(groupPart - 1);
    if (groupIdx >= 0 && groupIdx < m_groups.size()) {
        return createIndex(groupIdx, 0, static_cast<quintptr>(groupIdx + 1));
    }
    return QModelIndex();
}

QModelIndex GroupProxyModel::sibling(int row, int column, const QModelIndex& idx) const {
    if (!m_groupingActive || !idx.isValid() || !sourceModel()) {
        return QModelIndex();
    }
    return index(row, column, idx.parent());
}

int GroupProxyModel::rowCount(const QModelIndex& parent) const {
    if (!m_groupingActive || !sourceModel()) {
        return 0;
    }

    if (!parent.isValid()) {
        return m_groups.size();
    }

    quintptr pid = parent.internalId();
    if ((pid >> 32) == 0 && pid > 0) {
        int groupIdx = static_cast<int>(pid - 1);
        if (groupIdx >= 0 && groupIdx < m_groups.size()) {
            return m_groupMap[m_groups[groupIdx]].size();
        }
    }
    return 0;
}

int GroupProxyModel::columnCount(const QModelIndex& parent) const {
    Q_UNUSED(parent);
    if (!m_groupingActive || !sourceModel()) {
        return 0;
    }
    return sourceModel()->columnCount();
}

QVariant GroupProxyModel::data(const QModelIndex& index, int role) const {
    if (!m_groupingActive || !index.isValid() || !sourceModel()) {
        return QVariant();
    }

    quintptr id = index.internalId();
    if ((id >> 32) == 0 && id > 0) {
        int groupIdx = static_cast<int>(id - 1);
        if (groupIdx >= 0 && groupIdx < m_groups.size()) {
            QString groupName = m_groups[groupIdx];
            int count = m_groupMap[groupName].size();
            
            if (role == Qt::DisplayRole) {
                if (index.column() == 0) {
                    return QString("%1 (%2 items)").arg(groupName).arg(count);
                }
                return "";
            } else if (role == Qt::BackgroundRole) {
                return QColor("#1e1e2e");
            } else if (role == Qt::ForegroundRole) {
                return QColor("#89b4fa");
            } else if (role == Qt::FontRole) {
                QFont font;
                font.setBold(true);
                return font;
            }
        }
        return QVariant();
    }

    QModelIndex sourceIdx = mapToSource(index);
    if (!sourceIdx.isValid()) return QVariant();
    return sourceModel()->data(sourceIdx, role);
}

QVariant GroupProxyModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (!sourceModel()) return QVariant();
    return sourceModel()->headerData(section, orientation, role);
}

Qt::ItemFlags GroupProxyModel::flags(const QModelIndex& index) const {
    if (!m_groupingActive || !index.isValid() || !sourceModel()) {
        return Qt::NoItemFlags;
    }
    QModelIndex srcIdx = mapToSource(index);
    if (srcIdx.isValid()) {
        return sourceModel()->flags(srcIdx);
    }
    return Qt::ItemIsSelectable | Qt::ItemIsEnabled;
}

void GroupProxyModel::onSourceDataChanged(const QModelIndex& topLeft, const QModelIndex& bottomRight, const QList<int>& roles) {
    if (!m_groupingActive || !sourceModel()) return;
    if (roles.size() == 1 && roles.first() == Qt::DecorationRole) {
        if (topLeft.parent() == bottomRight.parent()) {
            for (int r = topLeft.row(); r <= bottomRight.row(); ++r) {
                QModelIndex srcIdx = sourceModel()->index(r, topLeft.column(), topLeft.parent());
                QModelIndex pIdx = mapFromSource(srcIdx);
                if (pIdx.isValid()) {
                    emit dataChanged(pIdx, pIdx, roles);
                }
            }
        }
        return;
    }
    rebuildGroups();
}
