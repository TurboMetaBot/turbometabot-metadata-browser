#pragma once

#include <QSortFilterProxyModel>
#include <QString>

/**
	Sort + folder filter for the review gallery (TMBI-95).
	Empty folder prefix = show all assets (default).
*/
class InjectorGalleryFilterProxy : public QSortFilterProxyModel
{
	Q_OBJECT

public:
	explicit InjectorGalleryFilterProxy(QObject* parent = nullptr);

	void setFolderFilter(const QString& folderPrefix, bool includeSubfolders);
	QString folderPrefix() const { return m_folderPrefix; }
	bool includeSubfolders() const { return m_includeSubfolders; }

protected:
	bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override;

private:
	QString m_folderPrefix;
	bool m_includeSubfolders = true;
};
