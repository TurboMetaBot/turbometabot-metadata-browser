#pragma once

#include <QStringList>
#include <QWidget>

class QCompleter;
class QLineEdit;
class QListWidget;
class QPushButton;
class QStringListModel;

/**
	Add/delete tag editor for Categories / Compatibilities (DesignContract §1.1).
	Display = (baseUnion − pendingRemoves) ∪ pendingAdds. No free-text replace.
*/
class InjectorTagListEditor : public QWidget
{
	Q_OBJECT

public:
	explicit InjectorTagListEditor(QWidget* parent = nullptr);

	/** Replace the selection-derived union. Keeps pending adds/removes when keepPending. */
	void setBaseTags(const QStringList& unionTags, bool keepPending = false);
	void clearPending();
	void clearAll();

	QStringList baseTags() const { return m_baseTags; }
	QStringList pendingAdds() const { return m_pendingAdds; }
	QStringList pendingRemoves() const { return m_pendingRemoves; }
	bool hasPending() const;
	/** True while the Add line has non-empty text (not yet committed with Add). */
	bool isComposing() const;
	bool hasEditActivity() const { return hasPending() || isComposing(); }
	/** Commit Add-line text into pendingAdds (same as pressing Add). */
	void commitCompose();

	/** Queue a path as pending Add (same rules as typing + Add). */
	void addTag(const QString& tag);

	/** Show/hide the Browse… button (Categories tree picker). */
	void setBrowseVisible(bool visible);

	/** Flattened path suggestions for the Add line (TMBI-121). Choosing one queues Add. */
	void setCompletionPaths(const QStringList& paths);

	/** Enables add/remove. When false, display still refreshes and the add line stays
		focusable (read-only) so the operator can click to switch field locks. */
	void setInteractive(bool enabled);
	bool isInteractive() const { return m_interactive; }

	QLineEdit* addLineEdit() const { return m_addEdit; }

signals:
	void pendingChanged();
	void editFocusRequested();
	/** Operator clicked Browse… — host should open a path picker and call addTag. */
	void browseRequested();

protected:
	bool eventFilter(QObject* watched, QEvent* event) override;

private:
	void rebuildList();
	void onAddClicked();
	void onRemoveClicked();
	void onCompletionActivated(const QString& path);
	static QStringList sortedUnique(const QStringList& values);

	QLineEdit* m_addEdit = nullptr;
	QPushButton* m_browseButton = nullptr;
	QPushButton* m_addButton = nullptr;
	QListWidget* m_list = nullptr;
	QCompleter* m_completer = nullptr;
	QStringListModel* m_completionModel = nullptr;
	QStringList m_baseTags;
	QStringList m_pendingAdds;
	QStringList m_pendingRemoves;
	bool m_interactive = true;
	bool m_rebuilding = false;
};
