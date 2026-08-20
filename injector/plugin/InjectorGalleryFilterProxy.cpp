#include "InjectorGalleryFilterProxy.h"

#include "InjectorAssetGalleryModel.h"

InjectorGalleryFilterProxy::InjectorGalleryFilterProxy(QObject* parent)
	: QSortFilterProxyModel(parent)
{
	setSortRole(InjectorAssetGalleryModel::SortRole);
	setDynamicSortFilter(true);
	setFilterCaseSensitivity(Qt::CaseInsensitive);
}

void InjectorGalleryFilterProxy::setFolderFilter(const QString& folderPrefix,
												 bool includeSubfolders)
{
	const QString normalized = folderPrefix;
	if (m_folderPrefix == normalized && m_includeSubfolders == includeSubfolders) {
		return;
	}
	m_folderPrefix = normalized;
	m_includeSubfolders = includeSubfolders;
	invalidateFilter();
}

bool InjectorGalleryFilterProxy::filterAcceptsRow(int sourceRow,
												  const QModelIndex& sourceParent) const
{
	if (sourceParent.isValid()) {
		return false;
	}
	if (m_folderPrefix.isEmpty()) {
		return true;
	}
	const QModelIndex idx = sourceModel()->index(sourceRow, InjectorAssetGalleryModel::NameColumn);
	const QString path =
		idx.data(InjectorAssetGalleryModel::RelativePathRole).toString();
	if (path.isEmpty()) {
		return false;
	}

	const int slash = path.lastIndexOf(QLatin1Char('/'));
	const QString parentDir = (slash < 0) ? QString() : path.left(slash);

	if (m_includeSubfolders) {
		if (parentDir == m_folderPrefix) {
			return true;
		}
		return parentDir.startsWith(m_folderPrefix + QLatin1Char('/'));
	}
	return parentDir == m_folderPrefix;
}
