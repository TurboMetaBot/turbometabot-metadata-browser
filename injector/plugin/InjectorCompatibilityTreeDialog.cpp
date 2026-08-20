#include "InjectorCompatibilityTreeDialog.h"

#include "InjectorCompatibilityPaths.h"

#include <QApplication>
#include <QCollator>
#include <QDialogButtonBox>
#include <QHash>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPushButton>
#include <QSet>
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

QString sourceLabel(InjectorCompatibilityPaths::Source source)
{
	using Source = InjectorCompatibilityPaths::Source;
	switch (source) {
	case Source::Cms:
		return QStringLiteral("CMS");
	case Source::StockXml:
		return QStringLiteral("stock");
	case Source::Mixed:
		return QStringLiteral("mixed");
	case Source::None:
	default:
		return QStringLiteral("none");
	}
}

QStringList filterPaths(const QStringList& all, const QString& needleRaw)
{
	const QString needle = needleRaw.trimmed();
	if (needle.isEmpty()) {
		return all;
	}
	QStringList out;
	out.reserve(qMin(all.size(), 4096));
	for (const QString& path : all) {
		if (path.contains(needle, Qt::CaseInsensitive)) {
			out.append(path);
		}
	}
	return out;
}

} // namespace

InjectorCompatibilityTreeDialog::InjectorCompatibilityTreeDialog(QWidget* parent)
	: QDialog(parent)
{
	setWindowTitle(QStringLiteral("Browse Compatibilities"));
	setWindowModality(Qt::WindowModal);
	setMinimumSize(480, 520);

	auto* root = new QVBoxLayout(this);

	m_status = new QLabel(this);
	m_status->setWordWrap(true);
	root->addWidget(m_status);

	m_filterEdit = new QLineEdit(this);
	m_filterEdit->setPlaceholderText(QStringLiteral("Filter paths… (e.g. Genesis 9, Urban Pop)"));
	m_filterEdit->setClearButtonEnabled(true);
	root->addWidget(m_filterEdit);

	m_filterTimer = new QTimer(this);
	m_filterTimer->setSingleShot(true);
	m_filterTimer->setInterval(kFilterDebounceMs);
	connect(m_filterTimer, &QTimer::timeout, this, &InjectorCompatibilityTreeDialog::applyFilter);
	connect(m_filterEdit, &QLineEdit::textChanged, this, &InjectorCompatibilityTreeDialog::scheduleFilter);

	m_model = new QStandardItemModel(this);
	m_tree = new QTreeView(this);
	m_tree->setModel(m_model);
	m_tree->setHeaderHidden(true);
	m_tree->setUniformRowHeights(true);
	m_tree->setExpandsOnDoubleClick(true);
	root->addWidget(m_tree, 1);

	auto* buttons = new QDialogButtonBox(this);
	auto* refreshBtn = buttons->addButton(QStringLiteral("Reload stock"), QDialogButtonBox::ActionRole);
	refreshBtn->setToolTip(QStringLiteral("Reload stock Compatibilities.xml (fast)"));
	auto* cmsBtn = buttons->addButton(QStringLiteral("Load CMS…"), QDialogButtonBox::ActionRole);
	cmsBtn->setToolTip(
		QStringLiteral("Merge the full installed CompatibilityBase tree from CMS "
					   "(may take several seconds on large libraries)"));
	buttons->addButton(QDialogButtonBox::Ok);
	buttons->addButton(QDialogButtonBox::Cancel);
	root->addWidget(buttons);

	connect(refreshBtn, &QPushButton::clicked, this, [this]() { refreshFromSource(); });
	connect(cmsBtn, &QPushButton::clicked, this, [this]() {
		m_status->setText(QStringLiteral("Loading full CMS compatibility tree…"));
		QApplication::setOverrideCursor(Qt::WaitCursor);
		InjectorCompatibilityPaths::refreshCompatibilityPathsIncludingCms();
		applyPaths(InjectorCompatibilityPaths::cachedPaths(),
			InjectorCompatibilityPaths::sessionMintedBases(), false);
		QApplication::restoreOverrideCursor();
		m_filterEdit->setFocus(Qt::OtherFocusReason);
	});
	connect(buttons, &QDialogButtonBox::accepted, this,
			&InjectorCompatibilityTreeDialog::onAcceptClicked);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	connect(m_tree, &QTreeView::activated, this, &InjectorCompatibilityTreeDialog::onTreeActivated);
	connect(m_tree->selectionModel(), &QItemSelectionModel::currentChanged, this,
			[this](const QModelIndex& current, const QModelIndex&) {
				if (!current.isValid()) {
					return;
				}
				const QString path = current.data(kPathRole).toString();
				if (!path.isEmpty() && m_filterEdit && m_filterEdit->text().trimmed().isEmpty()) {
					// Keep filter-status line when filtering; otherwise show selection path.
					m_status->setText(path);
				}
			});

	loadFromCache();
	m_filterEdit->setFocus(Qt::OtherFocusReason);
}

int InjectorCompatibilityTreeDialog::loadFromCache()
{
	const bool hadCache = InjectorCompatibilityPaths::hasCachedPaths();
	InjectorCompatibilityPaths::compatibilityPaths();
	applyPaths(InjectorCompatibilityPaths::cachedPaths(),
		InjectorCompatibilityPaths::sessionMintedBases(), hadCache);
	return m_installedPaths.size() + m_currentPackagePaths.size();
}

int InjectorCompatibilityTreeDialog::refreshFromSource()
{
	m_status->setText(QStringLiteral("Reloading stock compatibility bases…"));
	InjectorCompatibilityPaths::refreshCompatibilityPaths();
	applyPaths(InjectorCompatibilityPaths::cachedPaths(),
		InjectorCompatibilityPaths::sessionMintedBases(), false);
	return m_installedPaths.size() + m_currentPackagePaths.size();
}

void InjectorCompatibilityTreeDialog::scheduleFilter()
{
	if (m_filterTimer) {
		m_filterTimer->start();
	}
}

void InjectorCompatibilityTreeDialog::applyFilter()
{
	const QString needle = m_filterEdit ? m_filterEdit->text() : QString();
	const QStringList currentVisible = filterPaths(m_currentPackagePaths, needle);
	QStringList installedVisible = filterPaths(m_installedPaths, needle);
	QSet<QString> currentKeys;
	for (const QString& path : m_currentPackagePaths) {
		currentKeys.insert(path.toCaseFolded());
	}
	installedVisible.erase(
		std::remove_if(installedVisible.begin(), installedVisible.end(),
			[&](const QString& path) { return currentKeys.contains(path.toCaseFolded()); }),
		installedVisible.end());
	rebuildTree(installedVisible, currentVisible);
	updateStatusForView(m_lastApplyFromCache,
		installedVisible.size() + currentVisible.size());
}

void InjectorCompatibilityTreeDialog::updateStatusForView(bool fromCache, int matchedCount)
{
	const QString src = sourceLabel(InjectorCompatibilityPaths::cachedSource());
	const QString needle = m_filterEdit ? m_filterEdit->text().trimmed() : QString();
	const int total = m_installedPaths.size() + m_currentPackagePaths.size();
	const int matched = matchedCount >= 0 ? matchedCount : total;

	if (total == 0) {
		m_status->setText(
			QStringLiteral("No compatibility bases (%1). Free-text Add still works.")
				.arg(InjectorCompatibilityPaths::cachedStatusDetail()));
		return;
	}

	if (!needle.isEmpty()) {
		m_status->setText(QStringLiteral("Showing %1 of %2 bases matching \"%3\" (%4)")
							  .arg(matched)
							  .arg(total)
							  .arg(needle)
							  .arg(src));
	} else if (fromCache) {
		m_status->setText(QStringLiteral("%1 bases (%2, cached) — filter or select a path, then OK.")
							  .arg(total)
							  .arg(src));
	} else {
		m_status->setText(QStringLiteral("%1 bases (%2) — filter or select a path, then OK.")
							  .arg(total)
							  .arg(src));
	}
}

void InjectorCompatibilityTreeDialog::applyPaths(const QStringList& installedPaths,
	const QStringList& currentPackagePaths, bool fromCache)
{
	m_installedPaths = installedPaths;
	m_currentPackagePaths = currentPackagePaths;
	m_lastApplyFromCache = fromCache;
	applyFilter();
}

void InjectorCompatibilityTreeDialog::rebuildTree(const QStringList& installedPaths,
	const QStringList& currentPackagePaths)
{
	m_model->clear();
	auto* invisibleRoot = m_model->invisibleRootItem();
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

	const auto appendSection = [&](const QString& title, const QStringList& paths,
		const QString& emptyText) {
		auto* section = new QStandardItem(title);
		section->setEditable(false);
		invisibleRoot->appendRow(section);
		if (paths.isEmpty()) {
			auto* empty = new QStandardItem(emptyText);
			empty->setEditable(false);
			empty->setEnabled(false);
			section->appendRow(empty);
			return;
		}
		for (const QString& support : paths) {
			QString rest = support;
			if (rest.startsWith(QLatin1Char('/'))) rest = rest.mid(1);
			if (rest.isEmpty()) continue;
			const QStringList segments = rest.split(QLatin1Char('/'), Qt::SkipEmptyParts);
			QStandardItem* parent = section;
			QString built;
			for (const QString& segment : segments) {
				built += QLatin1Char('/') + segment;
				parent = ensureChild(parent, segment, built);
			}
		}
	};

	appendSection(QStringLiteral("Current Package"), currentPackagePaths,
		QStringLiteral("(No package CompatibilityBases)"));
	appendSection(QStringLiteral("Installed CMS"), installedPaths,
		QStringLiteral("(No installed compatibility paths loaded)"));

	m_tree->collapseAll();
	const QString needle = m_filterEdit ? m_filterEdit->text().trimmed() : QString();
	const int visibleCount = installedPaths.size() + currentPackagePaths.size();
	if (!needle.isEmpty() && visibleCount > 0 && visibleCount <= kExpandAllMatchLimit) {
		m_tree->expandAll();
	} else {
		m_tree->expandToDepth(0);
	}
}

void InjectorCompatibilityTreeDialog::onTreeActivated()
{
	onAcceptClicked();
}

void InjectorCompatibilityTreeDialog::onAcceptClicked()
{
	const QModelIndex current = m_tree->currentIndex();
	if (!current.isValid()) {
		m_status->setText(QStringLiteral("Select a compatibility path."));
		return;
	}
	const QString path = current.data(kPathRole).toString();
	if (path.isEmpty()) {
		m_status->setText(QStringLiteral("Select a compatibility path."));
		return;
	}
	m_selectedPath = path;
	accept();
}
