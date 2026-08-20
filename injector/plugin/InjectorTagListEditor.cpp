#include "InjectorTagListEditor.h"

#include <QAbstractItemView>
#include <QCompleter>
#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPushButton>
#include <QStringListModel>
#include <QVBoxLayout>

#include <algorithm>

InjectorTagListEditor::InjectorTagListEditor(QWidget* parent)
	: QWidget(parent)
{
	auto* root = new QVBoxLayout(this);
	root->setContentsMargins(0, 0, 0, 0);
	root->setSpacing(4);

	auto* addRow = new QHBoxLayout();
	m_addEdit = new QLineEdit(this);
	m_addEdit->setPlaceholderText(QStringLiteral("Add path…"));
	m_browseButton = new QPushButton(QStringLiteral("…"), this);
	m_browseButton->setFixedWidth(28);
	m_browseButton->setToolTip(QStringLiteral("Browse path tree"));
	m_browseButton->setVisible(false);
	m_addButton = new QPushButton(QStringLiteral("Add"), this);
	m_addButton->setFixedWidth(48);
	addRow->addWidget(m_addEdit, 1);
	addRow->addWidget(m_browseButton);
	addRow->addWidget(m_addButton);
	root->addLayout(addRow);

	m_completionModel = new QStringListModel(this);
	m_completer = new QCompleter(m_completionModel, this);
	m_completer->setCaseSensitivity(Qt::CaseInsensitive);
	m_completer->setFilterMode(Qt::MatchContains);
	m_completer->setCompletionMode(QCompleter::PopupCompletion);
	m_completer->setMaxVisibleItems(16);
	m_addEdit->setCompleter(m_completer);
	connect(m_completer, QOverload<const QString&>::of(&QCompleter::activated), this,
			&InjectorTagListEditor::onCompletionActivated);

	m_list = new QListWidget(this);
	m_list->setSelectionMode(QAbstractItemView::SingleSelection);
	m_list->setMinimumHeight(80);
	m_list->setMaximumHeight(140);
	root->addWidget(m_list);

	connect(m_addButton, &QPushButton::clicked, this, &InjectorTagListEditor::onAddClicked);
	connect(m_browseButton, &QPushButton::clicked, this, [this]() {
		emit editFocusRequested();
		if (m_interactive) {
			emit browseRequested();
		}
	});
	m_addEdit->installEventFilter(this);
	m_list->installEventFilter(this);
	m_list->viewport()->installEventFilter(this);
}

bool InjectorTagListEditor::eventFilter(QObject* watched, QEvent* event)
{
	if (watched == m_addEdit && event->type() == QEvent::KeyPress) {
		const auto* key = static_cast<const QKeyEvent*>(event);
		if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
			// Consume Return before QDialog auto-default buttons (Select All) see it (TMBI-177).
			onAddClicked();
			event->accept();
			return true;
		}
	}
	if (event->type() == QEvent::FocusIn && watched == m_addEdit) {
		emit editFocusRequested();
	} else if (event->type() == QEvent::MouseButtonPress
			   && (watched == m_list || watched == m_list->viewport())) {
		// Locked-out list is still clickable so the operator can switch field locks (TMBI-106).
		emit editFocusRequested();
		m_addEdit->setFocus(Qt::MouseFocusReason);
	}
	return QWidget::eventFilter(watched, event);
}

QStringList InjectorTagListEditor::sortedUnique(const QStringList& values)
{
	QStringList out = values;
	out.removeDuplicates();
	std::sort(out.begin(), out.end(), [](const QString& a, const QString& b) {
		return QString::localeAwareCompare(a, b) < 0;
	});
	return out;
}

bool InjectorTagListEditor::hasPending() const
{
	return !m_pendingAdds.isEmpty() || !m_pendingRemoves.isEmpty();
}

bool InjectorTagListEditor::isComposing() const
{
	return m_addEdit && !m_addEdit->text().trimmed().isEmpty();
}

void InjectorTagListEditor::commitCompose()
{
	onAddClicked();
}

void InjectorTagListEditor::setBrowseVisible(bool visible)
{
	if (m_browseButton) {
		m_browseButton->setVisible(visible);
	}
}

void InjectorTagListEditor::setCompletionPaths(const QStringList& paths)
{
	if (m_completionModel) {
		m_completionModel->setStringList(paths);
	}
}

void InjectorTagListEditor::onCompletionActivated(const QString& path)
{
	addTag(path);
}

void InjectorTagListEditor::addTag(const QString& tag)
{
	if (!m_interactive) {
		return;
	}
	const QString trimmed = tag.trimmed();
	if (trimmed.isEmpty()) {
		return;
	}
	m_addEdit->setText(trimmed);
	onAddClicked();
}

void InjectorTagListEditor::setInteractive(bool enabled)
{
	m_interactive = enabled;
	// Keep the add line focusable when locked-out so FocusIn can request a lock switch.
	m_addEdit->setEnabled(true);
	m_addEdit->setReadOnly(!enabled);
	m_addButton->setEnabled(enabled);
	if (m_browseButton) {
		m_browseButton->setEnabled(enabled);
	}
	rebuildList();
}

void InjectorTagListEditor::clearPending()
{
	m_pendingAdds.clear();
	m_pendingRemoves.clear();
	if (m_addEdit) {
		m_addEdit->clear();
	}
	rebuildList();
}

void InjectorTagListEditor::clearAll()
{
	m_baseTags.clear();
	m_pendingAdds.clear();
	m_pendingRemoves.clear();
	m_addEdit->clear();
	rebuildList();
}

void InjectorTagListEditor::setBaseTags(const QStringList& unionTags, bool keepPending)
{
	m_baseTags = sortedUnique(unionTags);
	if (!keepPending) {
		m_pendingAdds.clear();
		m_pendingRemoves.clear();
		if (m_addEdit) {
			m_addEdit->clear();
		}
	} else {
		// Drop pending removes that are no longer in the new union (nothing to remove).
		QStringList stillRemove;
		for (const QString& r : m_pendingRemoves) {
			if (m_baseTags.contains(r)) {
				stillRemove.append(r);
			}
		}
		m_pendingRemoves = stillRemove;
		// Pending adds that are now already in the union can stay (idempotent on Save) or drop.
		QStringList stillAdd;
		for (const QString& a : m_pendingAdds) {
			if (!m_baseTags.contains(a)) {
				stillAdd.append(a);
			}
		}
		m_pendingAdds = stillAdd;
	}
	rebuildList();
}

void InjectorTagListEditor::rebuildList()
{
	m_rebuilding = true;
	m_list->clear();

	QStringList effective = m_baseTags;
	for (const QString& r : m_pendingRemoves) {
		effective.removeAll(r);
	}
	for (const QString& a : m_pendingAdds) {
		if (!effective.contains(a)) {
			effective.append(a);
		}
	}
	effective = sortedUnique(effective);

	for (const QString& tag : effective) {
		auto* item = new QListWidgetItem(m_list);
		auto* row = new QWidget(m_list);
		auto* rowLay = new QHBoxLayout(row);
		rowLay->setContentsMargins(4, 0, 4, 0);
		rowLay->setSpacing(4);
		auto* label = new QLabel(tag, row);
		label->setTextInteractionFlags(Qt::TextSelectableByMouse);
		rowLay->addWidget(label, 1);
		auto* removeBtn = new QPushButton(QStringLiteral("✕"), row);
		removeBtn->setFixedWidth(28);
		removeBtn->setFlat(true);
		removeBtn->setEnabled(m_interactive);
		removeBtn->setProperty("tag", tag);
		connect(removeBtn, &QPushButton::clicked, this, &InjectorTagListEditor::onRemoveClicked);
		rowLay->addWidget(removeBtn);
		item->setSizeHint(row->sizeHint());
		m_list->setItemWidget(item, row);
	}
	m_rebuilding = false;
}

void InjectorTagListEditor::onAddClicked()
{
	if (!m_interactive) {
		return;
	}
	emit editFocusRequested();
	if (!m_interactive) {
		return;
	}
	const QString tag = m_addEdit->text().trimmed();
	if (tag.isEmpty()) {
		return;
	}
	m_addEdit->clear();

	// Undoing a pending remove restores the tag in the union display.
	const bool undoingRemove = m_pendingRemoves.contains(tag);
	if (undoingRemove) {
		m_pendingRemoves.removeAll(tag);
	}

	// Queue add even when the tag is already in the union: union means "some selected
	// asset has it", not "all do". Save applies categories_add idempotently per asset
	// (TMBI-109). Skip only when we merely undid a remove (tag returns via baseTags).
	if (!undoingRemove && !m_pendingAdds.contains(tag)) {
		m_pendingAdds.append(tag);
	}

	rebuildList();
	emit pendingChanged();
}


void InjectorTagListEditor::onRemoveClicked()
{
	if (!m_interactive || m_rebuilding) {
		return;
	}
	emit editFocusRequested();
	if (!m_interactive) {
		return;
	}
	auto* btn = qobject_cast<QPushButton*>(sender());
	if (!btn) {
		return;
	}
	const QString tag = btn->property("tag").toString();
	if (tag.isEmpty()) {
		return;
	}
	if (m_pendingAdds.contains(tag)) {
		m_pendingAdds.removeAll(tag);
	} else if (!m_pendingRemoves.contains(tag)) {
		m_pendingRemoves.append(tag);
	}
	rebuildList();
	emit pendingChanged();
}
