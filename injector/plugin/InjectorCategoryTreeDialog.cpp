#include "InjectorCategoryTreeDialog.h"

#include "InjectorCategoryPaths.h"

#include <QCollator>
#include <QDialogButtonBox>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QStandardItem>
#include <QStandardItemModel>
#include <QTreeView>
#include <QVBoxLayout>

#include <algorithm>

namespace {

constexpr int kPathRole = Qt::UserRole + 1;

QString defaultRoot()
{
	return QStringLiteral("Default");
}

QStandardItem* findOrCreateChild(QStandardItem* parent, const QString& label)
{
	if (!parent) {
		return nullptr;
	}
	for (int row = 0; row < parent->rowCount(); ++row) {
		if (QStandardItem* child = parent->child(row)) {
			if (child->text().compare(label, Qt::CaseInsensitive) == 0) {
				return child;
			}
		}
	}
	auto* item = new QStandardItem(label);
	item->setEditable(false);
	parent->appendRow(item);
	return item;
}

void sortItemChildren(QStandardItem* item)
{
	if (!item) {
		return;
	}
	const int childCount = item->rowCount();
	if (childCount > 1) {
		QList<QList<QStandardItem*>> rows;
		rows.reserve(childCount);
		for (int row = 0; row < childCount; ++row) {
			rows.append(item->takeRow(0));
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
			item->appendRow(row);
		}
	}
	for (int row = 0; row < item->rowCount(); ++row) {
		sortItemChildren(item->child(row));
	}
}

} // namespace

InjectorCategoryTreeDialog::InjectorCategoryTreeDialog(QWidget* parent)
	: QDialog(parent)
{
	setWindowTitle(QStringLiteral("Browse Categories"));
	setWindowModality(Qt::WindowModal);
	setMinimumSize(420, 480);

	auto* root = new QVBoxLayout(this);

	m_status = new QLabel(this);
	m_status->setWordWrap(true);
	root->addWidget(m_status);

	m_model = new QStandardItemModel(this);
	m_tree = new QTreeView(this);
	m_tree->setModel(m_model);
	m_tree->setHeaderHidden(true);
	m_tree->setUniformRowHeights(true);
	m_tree->setExpandsOnDoubleClick(true);
	root->addWidget(m_tree, 1);

	auto* buttons = new QDialogButtonBox(this);
	auto* refreshBtn = buttons->addButton(QStringLiteral("Reload"), QDialogButtonBox::ActionRole);
	refreshBtn->setToolTip(QStringLiteral("Reload Categories.txt stock list"));
	buttons->addButton(QDialogButtonBox::Ok);
	buttons->addButton(QDialogButtonBox::Cancel);
	root->addWidget(buttons);

	connect(refreshBtn, &QPushButton::clicked, this, [this]() { refreshFromStock(); });
	connect(buttons, &QDialogButtonBox::accepted, this, &InjectorCategoryTreeDialog::onAcceptClicked);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	connect(m_tree, &QTreeView::activated, this, &InjectorCategoryTreeDialog::onTreeActivated);
	connect(m_tree->selectionModel(), &QItemSelectionModel::currentChanged, this,
			[this](const QModelIndex& current, const QModelIndex&) {
				if (!current.isValid()) {
					return;
				}
				const QString path = current.data(kPathRole).toString();
				if (!path.isEmpty()) {
					m_status->setText(path);
				}
			});

	loadFromCache();
}

int InjectorCategoryTreeDialog::loadFromCache()
{
	const bool hadCache = InjectorCategoryPaths::hasCachedDefaultCategoryPaths();
	const QStringList paths = InjectorCategoryPaths::defaultCategoryPaths();
	applyPaths(paths, hadCache);
	return paths.size();
}

int InjectorCategoryTreeDialog::refreshFromStock()
{
	m_status->setText(QStringLiteral("Reloading stock categories…"));
	const QStringList paths = InjectorCategoryPaths::refreshDefaultCategoryPaths();
	applyPaths(paths, false);
	return paths.size();
}

void InjectorCategoryTreeDialog::applyPaths(const QStringList& supportPaths, bool fromCache)
{
	rebuildTree(supportPaths);
	if (supportPaths.isEmpty()) {
		m_status->setText(
			QStringLiteral("No stock categories — deploy Categories.txt beside the plugin."));
	} else if (fromCache) {
		m_status->setText(QStringLiteral(
			"%1 stock categories (cached) — select a path, then OK.").arg(supportPaths.size()));
	} else {
		m_status->setText(
			QStringLiteral("%1 stock categories — select a path, then OK.").arg(supportPaths.size()));
	}
}

void InjectorCategoryTreeDialog::rebuildTree(const QStringList& supportPaths)
{
	m_model->clear();
	const QString rootPath = defaultRoot();
	auto* root = new QStandardItem(rootPath);
	root->setEditable(false);
	root->setData(InjectorCategoryPaths::toSupportPath(rootPath), kPathRole);
	m_model->appendRow(root);

	const QString prefix = QLatin1Char('/') + rootPath + QLatin1Char('/');
	for (const QString& support : supportPaths) {
		QString rest = support;
		if (rest.startsWith(prefix, Qt::CaseInsensitive)) {
			rest = rest.mid(prefix.length());
		} else if (rest.compare(QLatin1Char('/') + rootPath, Qt::CaseInsensitive) == 0) {
			continue;
		} else {
			continue;
		}

		QStandardItem* parent = root;
		const QStringList segments = rest.split(QLatin1Char('/'), Qt::SkipEmptyParts);
		QString built = InjectorCategoryPaths::toSupportPath(rootPath);
		for (const QString& segment : segments) {
			parent = findOrCreateChild(parent, segment);
			built += QLatin1Char('/') + segment;
			if (parent) {
				parent->setData(built, kPathRole);
			}
		}
	}

	sortItemChildren(root);
	m_tree->collapseAll();
	m_tree->expandToDepth(0);
}

void InjectorCategoryTreeDialog::onTreeActivated()
{
	onAcceptClicked();
}

void InjectorCategoryTreeDialog::onAcceptClicked()
{
	const QModelIndex current = m_tree->currentIndex();
	if (!current.isValid()) {
		m_status->setText(QStringLiteral("Select a category path."));
		return;
	}
	const QString path = current.data(kPathRole).toString();
	if (path.isEmpty()) {
		m_status->setText(QStringLiteral("Select a category path."));
		return;
	}
	m_selectedPath = path;
	accept();
}
