#pragma once

#include <QDialog>
#include <QStringList>

class QLabel;
class QLineEdit;
class QStandardItemModel;
class QTimer;
class QTreeView;

/**
	Cascading CompatibilityBase path picker (TMBI-119/120). Window-modal.
	Uses InjectorCompatibilityPaths cache (CMS / stock / session mints).
	Filter box narrows the tree by path substring (needed for full CMS loads).
*/
class InjectorCompatibilityTreeDialog : public QDialog
{
	Q_OBJECT

public:
	explicit InjectorCompatibilityTreeDialog(QWidget* parent = nullptr);

	QString selectedPath() const { return m_selectedPath; }

	int loadFromCache();
	int refreshFromSource();

private:
	void applyPaths(const QStringList& installedPaths,
					const QStringList& currentPackagePaths, bool fromCache);
	void rebuildTree(const QStringList& installedPaths,
					 const QStringList& currentPackagePaths);
	void applyFilter();
	void scheduleFilter();
	void updateStatusForView(bool fromCache, int matchedCount = -1);
	void onTreeActivated();
	void onAcceptClicked();

	QTreeView* m_tree = nullptr;
	QStandardItemModel* m_model = nullptr;
	QLabel* m_status = nullptr;
	QLineEdit* m_filterEdit = nullptr;
	QTimer* m_filterTimer = nullptr;
	QStringList m_installedPaths;
	QStringList m_currentPackagePaths;
	QString m_selectedPath;
	bool m_lastApplyFromCache = false;
};
