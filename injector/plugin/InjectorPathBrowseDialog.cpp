#include "InjectorPathBrowseDialog.h"

#include <QCollator>
#include <QDialogButtonBox>
#include <QHash>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QStandardItem>
#include <QStandardItemModel>
#include <QTimer>
#include <QTreeView>
#include <QVBoxLayout>

#include <algorithm>

namespace {

constexpr int kPathRole = Qt::UserRole + 1;
constexpr int kFilterDebounceMs = 150;
constexpr int kExpandAllMatchLimit = 400;

QStringList filterPaths(const QStringList& all, const QString& needleRaw)
{
	const QString needle = needleRaw.trimmed();
	if (needle.isEmpty()) {
		return all;
	}
	QStringList out;
	for (const QString& path : all) {
		if (path.contains(needle, Qt::CaseInsensitive)) {
			out.append(path);
		}
	}
	return out;
}

} // namespace

InjectorPathBrowseDialog::InjectorPathBrowseDialog(const QString& title, QWidget* parent)
	: QDialog(parent)
{
	setWindowTitle(title);
	setWindowModality(Qt::WindowModal);
	setMinimumSize(480, 520);

	auto* root = new QVBoxLayout(this);
	m_status = new QLabel(this);
	m_status->setWordWrap(true);
	root->addWidget(m_status);

	m_filterEdit = new QLineEdit(this);
	m_filterEdit->setPlaceholderText(QStringLiteral("Filter paths…"));
	m_filterEdit->setClearButtonEnabled(true);
	root->addWidget(m_filterEdit);

	m_filterTimer = new QTimer(this);
	m_filterTimer->setSingleShot(true);
	m_filterTimer->setInterval(kFilterDebounceMs);
	connect(m_filterTimer, &QTimer::timeout, this, &InjectorPathBrowseDialog::applyFilter);
	connect(m_filterEdit, &QLineEdit::textChanged, this, &InjectorPathBrowseDialog::scheduleFilter);

	m_model = new QStandardItemModel(this);
	m_tree = new QTreeView(this);
	m_tree->setModel(m_model);
	m_tree->setHeaderHidden(true);
	m_tree->setUniformRowHeights(true);
	m_tree->setExpandsOnDoubleClick(true);
	root->addWidget(m_tree, 1);

	auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
	root->addWidget(buttons);
	connect(buttons, &QDialogButtonBox::accepted, this, &InjectorPathBrowseDialog::onAcceptClicked);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	connect(m_tree, &QTreeView::activated, this, &InjectorPathBrowseDialog::onAcceptClicked);
	connect(m_tree->selectionModel(), &QItemSelectionModel::currentChanged, this,
			[this](const QModelIndex& current, const QModelIndex&) {
				if (!current.isValid() || !m_filterEdit) {
					return;
				}
				if (!m_filterEdit->text().trimmed().isEmpty()) {
					return;
				}
				const QString path = current.data(kPathRole).toString();
				if (!path.isEmpty()) {
					m_status->setText(path);
				}
			});

	m_filterEdit->setFocus(Qt::OtherFocusReason);
}

void InjectorPathBrowseDialog::setPaths(const QStringList& paths)
{
	m_allPaths = paths;
	applyFilter();
}

void InjectorPathBrowseDialog::scheduleFilter()
{
	if (m_filterTimer) {
		m_filterTimer->start();
	}
}

void InjectorPathBrowseDialog::applyFilter()
{
	const QStringList visible =
		filterPaths(m_allPaths, m_filterEdit ? m_filterEdit->text() : QString());
	rebuildTree(visible);
	updateStatus();
}

void InjectorPathBrowseDialog::updateStatus()
{
	const QString needle = m_filterEdit ? m_filterEdit->text().trimmed() : QString();
	const int total = m_allPaths.size();
	if (total == 0) {
		m_status->setText(QStringLiteral("No paths available."));
		return;
	}
	if (!needle.isEmpty()) {
		const int matched = filterPaths(m_allPaths, needle).size();
		m_status->setText(
			QStringLiteral("Showing %1 of %2 matching \"%3\"").arg(matched).arg(total).arg(needle));
	} else {
		m_status->setText(
			QStringLiteral("%1 paths — filter or select, then OK.").arg(total));
	}
}

void InjectorPathBrowseDialog::rebuildTree(const QStringList& supportPaths)
{
	m_model->clear();
	QStandardItem* invisibleRoot = m_model->invisibleRootItem();
	QHash<quintptr, QHash<QString, QStandardItem*>> childIndex;

	const auto ensureChild = [&](QStandardItem* parent, const QString& segment,
								 const QString& builtPath) -> QStandardItem* {
		auto& map = childIndex[reinterpret_cast<quintptr>(parent)];
		if (QStandardItem* existing = map.value(segment)) {
			return existing;
		}
		auto* item = new QStandardItem(segment);
		item->setEditable(false);
		item->setData(builtPath, kPathRole);
		parent->appendRow(item);
		map.insert(segment, item);
		return item;
	};

	for (const QString& support : supportPaths) {
		const bool leadingSlash = support.startsWith(QLatin1Char('/'));
		QString rest = support;
		if (leadingSlash) {
			rest = rest.mid(1);
		}
		if (rest.isEmpty()) {
			continue;
		}
		const QStringList segments = rest.split(QLatin1Char('/'), Qt::SkipEmptyParts);
		QStandardItem* parent = invisibleRoot;
		QString built;
		for (const QString& segment : segments) {
			if (leadingSlash) {
				built += QLatin1Char('/') + segment;
			} else if (built.isEmpty()) {
				built = segment;
			} else {
				built += QLatin1Char('/') + segment;
			}
			parent = ensureChild(parent, segment, built);
		}
	}

	const int rootCount = invisibleRoot->rowCount();
	if (rootCount > 1) {
		QList<QList<QStandardItem*>> rows;
		rows.reserve(rootCount);
		for (int row = 0; row < rootCount; ++row) {
			rows.append(invisibleRoot->takeRow(0));
		}
		QCollator collator(QLocale::system());
		collator.setNumericMode(true);
		collator.setCaseSensitivity(Qt::CaseInsensitive);
		std::sort(rows.begin(), rows.end(), [&](const QList<QStandardItem*>& a,
												const QList<QStandardItem*>& b) {
			const QString left = a.isEmpty() || !a.first() ? QString() : a.first()->text();
			const QString right = b.isEmpty() || !b.first() ? QString() : b.first()->text();
			return collator.compare(left, right) < 0;
		});
		for (const QList<QStandardItem*>& row : rows) {
			invisibleRoot->appendRow(row);
		}
	}

	m_tree->collapseAll();
	const QString needle = m_filterEdit ? m_filterEdit->text().trimmed() : QString();
	if (!needle.isEmpty() && !supportPaths.isEmpty() && supportPaths.size() <= kExpandAllMatchLimit) {
		m_tree->expandAll();
	} else {
		m_tree->expandToDepth(0);
	}
}

void InjectorPathBrowseDialog::onAcceptClicked()
{
	const QModelIndex current = m_tree->currentIndex();
	if (!current.isValid()) {
		m_status->setText(QStringLiteral("Select a path."));
		return;
	}
	const QString path = current.data(kPathRole).toString();
	if (path.isEmpty()) {
		m_status->setText(QStringLiteral("Select a path."));
		return;
	}
	m_selectedPath = path;
	accept();
}
