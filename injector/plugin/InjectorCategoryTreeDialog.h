#pragma once

#include <QDialog>
#include <QStringList>

class QLabel;
class QStandardItemModel;
class QTreeView;

/**
	Cascading category path picker (TMBI-118 / TMBI-125). Window-modal to the review dialog.
	Selection returns a Support-form path (/Default/...).
	Uses InjectorCategoryPaths stock list + process cache; Reload rereads Categories.txt.
*/
class InjectorCategoryTreeDialog : public QDialog
{
	Q_OBJECT

public:
	explicit InjectorCategoryTreeDialog(QWidget* parent = nullptr);

	/** Support-form path chosen by the operator (empty if cancelled). */
	QString selectedPath() const { return m_selectedPath; }

	/** Populate from cache (loads stock once if empty). Returns path count. */
	int loadFromCache();

	/** Force stock-file reload into cache and rebuild. Returns path count. */
	int refreshFromStock();

private:
	void applyPaths(const QStringList& supportPaths, bool fromCache);
	void rebuildTree(const QStringList& supportPaths);
	void onTreeActivated();
	void onAcceptClicked();

	QTreeView* m_tree = nullptr;
	QStandardItemModel* m_model = nullptr;
	QLabel* m_status = nullptr;
	QString m_selectedPath;
};
