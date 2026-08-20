#pragma once

#include <QDialog>
#include <QStringList>

class QLabel;
class QLineEdit;
class QStandardItemModel;
class QTimer;
class QTreeView;

/**
	Generic cascading path picker with filter (ContentType / shared browse UI).
	Paths may be slash-separated with or without a leading '/'.
*/
class InjectorPathBrowseDialog : public QDialog
{
	Q_OBJECT

public:
	explicit InjectorPathBrowseDialog(const QString& title, QWidget* parent = nullptr);

	void setPaths(const QStringList& paths);
	QString selectedPath() const { return m_selectedPath; }

private:
	void applyFilter();
	void scheduleFilter();
	void rebuildTree(const QStringList& paths);
	void updateStatus();
	void onAcceptClicked();

	QTreeView* m_tree = nullptr;
	QStandardItemModel* m_model = nullptr;
	QLabel* m_status = nullptr;
	QLineEdit* m_filterEdit = nullptr;
	QTimer* m_filterTimer = nullptr;
	QStringList m_allPaths;
	QString m_selectedPath;
};
