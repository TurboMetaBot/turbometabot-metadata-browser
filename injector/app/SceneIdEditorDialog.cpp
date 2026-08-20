#include "SceneIdEditorDialog.h"

#include "ContextRootInference.h"
#include "tmbi/MetadataModel.h"

#include <QAbstractItemView>
#include <QBrush>
#include <QColor>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSet>
#include <QSettings>
#include <QSplitter>
#include <QTableWidget>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <functional>

namespace {
constexpr int kOriginalValueRole = Qt::UserRole + 10;
constexpr int kOriginalRefRole = Qt::UserRole + 11;
constexpr int kBaselineRowRole = Qt::UserRole + 12;
constexpr int kOriginalReviewTextRole = Qt::UserRole + 13;

void configureResizableHeader(QHeaderView* header,
							  const QList<int>& defaultWidths,
							  const QString& settingsKey)
{
	QSignalBlocker blocker(header);
	QSettings settings(QStringLiteral("TurboMetaBot"), QStringLiteral("Injector"));
	const QByteArray saved = settings.value(settingsKey).toByteArray();
	bool restored = !saved.isEmpty() && header->restoreState(saved);
	header->setStretchLastSection(false);
	header->setMinimumSectionSize(40);
	if (restored) {
		for (int column = 0; column < header->count(); ++column) {
			const int width = header->sectionSize(column);
			if (width < 40 || width > 4096) {
				restored = false;
				break;
			}
		}
	}
	for (int column = 0; column < header->count(); ++column) {
		header->setSectionResizeMode(column, QHeaderView::Interactive);
		if (!restored && column < defaultWidths.size()) {
			header->resizeSection(column, defaultWidths.at(column));
		}
	}
	QObject::connect(header, &QHeaderView::sectionResized, header,
		[header, settingsKey](int, int, int) {
			QSettings persisted(QStringLiteral("TurboMetaBot"), QStringLiteral("Injector"));
			persisted.setValue(settingsKey, header->saveState());
		});
}

class ExplicitSelectionComboBox final : public QComboBox
{
public:
	using QComboBox::QComboBox;

protected:
	void wheelEvent(QWheelEvent* event) override
	{
		// A closed selector must never consume incidental table scrolling.
		// Selection remains available through an opened popup or keyboard.
		event->ignore();
	}
};
} // namespace

SceneIdEditorDialog::SceneIdEditorDialog(QWidget* parent)
	: QDialog(parent)
{
	setWindowTitle(QStringLiteral("Confirm Scene IDs"));
	setModal(true);
	setWindowFlags(windowFlags() | Qt::WindowMaximizeButtonHint);
	QSettings settings(QStringLiteral("TurboMetaBot"), QStringLiteral("Injector"));
	const QByteArray savedGeometry =
		settings.value(QStringLiteral("scene_id_editor/geometry")).toByteArray();
	if (savedGeometry.isEmpty() || !restoreGeometry(savedGeometry)) {
		resize(1150, 700);
	}

	auto* layout = new QVBoxLayout(this);
	m_summary = new QLabel(this);
	m_summary->setWordWrap(true);
	layout->addWidget(m_summary);

	auto* evidenceHeader = new QHBoxLayout;
	auto* candidatesLabel = new QLabel(
		QStringLiteral("Geometry-loading DUFs and instantiated Scene IDs "
					   "(evidence only — visibility does not emit metadata)"),
		this);
	auto* toggleEvidence = new QPushButton(QStringLiteral("Hide hierarchy evidence"), this);
	toggleEvidence->setObjectName(QStringLiteral("sceneIdEvidenceToggle"));
	m_useCandidateButton = new QPushButton(QStringLiteral("Use selected candidate"), this);
	m_useCandidateButton->setObjectName(QStringLiteral("sceneIdUseCandidateButton"));
	m_useCandidateButton->setEnabled(false);
	evidenceHeader->addWidget(candidatesLabel, 1);
	evidenceHeader->addWidget(m_useCandidateButton);
	evidenceHeader->addWidget(toggleEvidence);
	layout->addLayout(evidenceHeader);

	auto* splitter = new QSplitter(Qt::Vertical, this);
	splitter->setObjectName(QStringLiteral("sceneIdSplitter"));
	splitter->setChildrenCollapsible(true);
	splitter->setHandleWidth(8);
	auto* candidatePane = new QWidget(splitter);
	candidatePane->setObjectName(QStringLiteral("sceneIdCandidatePane"));
	auto* candidateLayout = new QVBoxLayout(candidatePane);
	candidateLayout->setContentsMargins(0, 0, 0, 0);
	m_candidateTree = new QTreeWidget(candidatePane);
	m_candidateTree->setObjectName(QStringLiteral("sceneIdCandidateTree"));
	m_candidateTree->setColumnCount(4);
	m_candidateTree->setHeaderLabels(
		{QStringLiteral("Loader DUF / Object"),
		 QStringLiteral("Scene ID"),
		 QStringLiteral("Parent"),
		 QStringLiteral("Inference state / reason")});
	configureResizableHeader(m_candidateTree->header(), {520, 460, 240, 360},
		QStringLiteral("scene_id_editor/candidate_header"));
	m_candidateTree->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
	m_candidateTree->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
	m_candidateTree->setAlternatingRowColors(true);
	m_candidateTree->setSelectionMode(QAbstractItemView::SingleSelection);
	candidateLayout->addWidget(m_candidateTree);

	auto* verifiedPane = new QWidget(splitter);
	auto* verifiedLayout = new QVBoxLayout(verifiedPane);
	verifiedLayout->setContentsMargins(0, 0, 0, 0);
	auto* verifiedLabel =
		new QLabel(QStringLiteral("Verified mapping set (written after Continue)"), verifiedPane);
	verifiedLayout->addWidget(verifiedLabel);

	m_table = new QTableWidget(verifiedPane);
	m_table->setObjectName(QStringLiteral("sceneIdVerifiedTable"));
	m_table->setColumnCount(4);
	m_table->setHorizontalHeaderLabels(
		{QStringLiteral("Mesh / Scene ID"),
		 QStringLiteral("CompatibilityBase (REF)"),
		 QStringLiteral("Confidence"),
		 QStringLiteral("Needs review")});
	configureResizableHeader(m_table->horizontalHeader(), {560, 560, 110, 120},
		QStringLiteral("scene_id_editor/verified_header"));
	m_table->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
	m_table->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
	m_table->verticalHeader()->setVisible(false);
	m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
	m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);
	m_table->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
	verifiedLayout->addWidget(m_table, 1);

	auto* rowButtons = new QHBoxLayout;
	auto* addButton = new QPushButton(QStringLiteral("Add mapping"), verifiedPane);
	m_removeButton = new QPushButton(QStringLiteral("Remove selected"), verifiedPane);
	m_removeButton->setEnabled(false);
	rowButtons->addWidget(addButton);
	rowButtons->addWidget(m_removeButton);
	rowButtons->addStretch();
	verifiedLayout->addLayout(rowButtons);
	splitter->addWidget(candidatePane);
	splitter->addWidget(verifiedPane);
	splitter->setStretchFactor(0, 1);
	splitter->setStretchFactor(1, 1);
	candidatePane->setVisible(false);
	toggleEvidence->setText(QStringLiteral("Show hierarchy evidence"));
	splitter->setSizes({0, 640});
	layout->addWidget(splitter, 1);
	connect(toggleEvidence, &QPushButton::clicked, this, [candidatePane, splitter, toggleEvidence]() {
		const bool show = !candidatePane->isVisible();
		candidatePane->setVisible(show);
		toggleEvidence->setText(show ? QStringLiteral("Hide hierarchy evidence")
									 : QStringLiteral("Show hierarchy evidence"));
		if (show) {
			splitter->setSizes({300, qMax(340, splitter->height() - 300)});
		}
	});
	connect(m_candidateTree, &QTreeWidget::itemSelectionChanged, this, [this]() {
		const auto selected = m_candidateTree->selectedItems();
		m_useCandidateButton->setEnabled(
			selected.size() == 1 && !selected.first()->data(0, Qt::UserRole).toString().isEmpty());
	});
	connect(m_useCandidateButton,
			&QPushButton::clicked,
			this,
			&SceneIdEditorDialog::useSelectedCandidate);
	connect(addButton, &QPushButton::clicked, this, [this]() {
		tmbi::ObjectCompatibilityDraft row;
		row.provenance = QStringLiteral("context_root.operator_create");
		row.needsReview = true;
		appendRow(row, false);
		m_table->setCurrentCell(m_table->rowCount() - 1, 0);
		m_table->editItem(m_table->item(m_table->rowCount() - 1, 0));
		updateSummary();
	});
	connect(m_removeButton, &QPushButton::clicked, this, &SceneIdEditorDialog::removeSelectedRows);
	connect(m_table, &QTableWidget::itemSelectionChanged, this, [this]() {
		m_removeButton->setEnabled(!m_table->selectionModel()->selectedRows().isEmpty());
	});
	connect(m_table, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* item) {
		if (item) {
			updateRowChangeState(item->row());
			updateSummary();
		}
	});

	auto* buttons = new QDialogButtonBox(this);
	QPushButton* continueBtn =
		buttons->addButton(QStringLiteral("Continue"), QDialogButtonBox::AcceptRole);
	buttons->addButton(QDialogButtonBox::Cancel);
	continueBtn->setDefault(true);
	connect(buttons, &QDialogButtonBox::accepted, this, &SceneIdEditorDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	layout->addWidget(buttons);
}

bool SceneIdEditorDialog::loadProposals(const QVector<tmbi::ObjectCompatibilityDraft>& proposals,
										const QStringList& mintedBases,
										const QString& productName,
										const QVector<tmbi::AssetDraft>& assets,
										const QHash<QString, QString>& baseOwners,
										const QHash<QString, QString>& loaderBases,
										const QSet<QString>& packageInternalRefs)
{
	m_mintedBases = mintedBases;
	m_baseOwners = baseOwners;
	m_loaderBases = loaderBases;
	m_productName = productName;
	if (m_mintedBases.isEmpty()) {
		return false;
	}
	m_table->setRowCount(0);
	m_candidateTree->clear();
	// Defining loader ownership follows the Scene ID, not the base path: a base
	// held by an orchestration/review loader (or a first-writer inference entry)
	// must never capture a confirmed row that belongs to the piece's own loader.
	// Proposed roots win; remaining package-internal nodes fill in for
	// operator-created rows. External figure/spec references are never candidates.
	m_sceneIdOwners.clear();
	for (const auto& asset : assets) {
		for (const auto& node : asset.sceneNodes) {
			if (!tmbi::isPackageInternalDsfNode(packageInternalRefs, node)
				|| node.url.trimmed().isEmpty()) {
				continue;
			}
			if (node.contextRootState == QLatin1String("proposed")
				&& !m_sceneIdOwners.contains(node.url)) {
				m_sceneIdOwners.insert(node.url, asset.relativePath);
			}
		}
	}
	for (const auto& asset : assets) {
		for (const auto& node : asset.sceneNodes) {
			if (!tmbi::isPackageInternalDsfNode(packageInternalRefs, node)
				|| node.url.trimmed().isEmpty()) {
				continue;
			}
			if (!m_sceneIdOwners.contains(node.url)) {
				m_sceneIdOwners.insert(node.url, asset.relativePath);
			}
		}
	}
	for (const auto& asset : assets) {
		QVector<const tmbi::AssetDraft::SceneNodeEvidence*> geometryNodes;
		for (const auto& node : asset.sceneNodes) {
			if (tmbi::isPackageInternalDsfNode(packageInternalRefs, node)) {
				geometryNodes.append(&node);
			}
		}
		if (geometryNodes.isEmpty()) {
			continue;
		}

		auto* loader = new QTreeWidgetItem(m_candidateTree);
		loader->setText(0, asset.relativePath);
		loader->setToolTip(0, asset.relativePath);
		int proposed = 0;
		int suppressed = 0;
		int review = 0;
		for (const auto* node : geometryNodes) {
			if (node->contextRootState == QLatin1String("proposed")) {
				++proposed;
			} else if (node->contextRootState == QLatin1String("suppressed")) {
				++suppressed;
			} else if (node->contextRootState == QLatin1String("review")) {
				++review;
			}
		}
		loader->setText(3,
			asset.compatibilityExplicitNone
				? QStringLiteral("operator: no compatibility")
				: QStringLiteral("%1 proposed, %2 suppressed, %3 review")
					  .arg(proposed)
					  .arg(suppressed)
					  .arg(review));
		if (asset.compatibilityExplicitNone) {
			loader->setForeground(3, QColor(90, 90, 150));
		}
		loader->setExpanded(false);
		const QString candidateBase = m_loaderBases.value(asset.relativePath,
			asset.compatibilityBase.trimmed());

		for (const auto* node : geometryNodes) {
			auto* item = new QTreeWidgetItem(loader);
			const QString display = !node->label.isEmpty() ? node->label
													  : (!node->name.isEmpty() ? node->name : node->id);
			item->setText(0, display);
			item->setText(1, node->url);
			item->setToolTip(1, node->url);
			item->setText(2, node->parent);
			item->setToolTip(2, node->parent);
			QString state = node->contextRootState;
			if (!node->contextRootReason.isEmpty()) {
				state += QStringLiteral(" — ") + node->contextRootReason;
			}
			if (asset.compatibilityExplicitNoneSceneIds.contains(node->url)) {
				state += QStringLiteral("; operator: no compatibility");
			}
			item->setText(3, state);
			item->setToolTip(3, state);
			item->setData(0, Qt::UserRole, node->url);
			item->setData(0, Qt::UserRole + 1, candidateBase);
			item->setData(0, Qt::UserRole + 2, asset.relativePath);
			if (node->contextRootState == QLatin1String("proposed")) {
				item->setForeground(3, QColor(0, 120, 0));
			} else if (node->contextRootState == QLatin1String("suppressed")) {
				item->setForeground(3, QColor(110, 110, 110));
			} else if (node->contextRootState == QLatin1String("review")) {
				item->setBackground(3, QColor(255, 230, 160));
			}
		}
	}
	for (const auto& row : proposals) {
		appendRow(row, true);
	}
	QSet<QString> existingValues;
	for (int row = 0; row < m_table->rowCount(); ++row) {
		if (const auto* item = m_table->item(row, 0)) {
			existingValues.insert(item->text().trimmed());
		}
	}
	for (const auto& asset : assets) {
		for (const QString& sceneId : asset.compatibilityExplicitNoneSceneIds) {
			if (sceneId.trimmed().isEmpty() || existingValues.contains(sceneId.trimmed())) continue;
			tmbi::ObjectCompatibilityDraft declined;
			declined.value = sceneId.trimmed();
			declined.provenance = QStringLiteral("context_root.operator_no_compatibility");
			appendRow(declined, true);
			m_table->item(m_table->rowCount() - 1, 0)
				->setData(Qt::UserRole + 3, asset.relativePath);
			existingValues.insert(sceneId.trimmed());
		}
	}
	m_originalRowCount = m_table->rowCount();
	updateSummary();
	return true;
}

void SceneIdEditorDialog::updateSummary()
{
	int reviewCount = 0;
	for (int r = 0; r < m_table->rowCount(); ++r) {
		if (m_table->item(r, 3) && !m_table->item(r, 3)->text().isEmpty()) {
			++reviewCount;
		}
	}
	int added = 0;
	int edited = 0;
	int removed = 0;
	changeCounts(&added, &edited, &removed);
	const int changed = added + edited + removed;
	m_summary->setText(
		QStringLiteral(
			"Product: <b>%1</b><br/>"
			"Confirm which geometry (Scene ID) belongs with each minted CompatibilityBase "
			"before category inference continues. "
			"%2 pair(s); %3 flagged for review.<br/>"
			"<b>%4 mapping change(s)</b> - %5 added, %6 edited, %7 removed.")
			.arg(m_productName.toHtmlEscaped())
			.arg(m_table->rowCount())
			.arg(reviewCount)
			.arg(changed)
			.arg(added)
			.arg(edited)
			.arg(removed));
}

void SceneIdEditorDialog::appendRow(const tmbi::ObjectCompatibilityDraft& row, bool baseline)
{
	const int r = m_table->rowCount();
	m_table->insertRow(r);
	auto* valueItem = new QTableWidgetItem(row.value);
	valueItem->setData(Qt::UserRole, row.confidence);
	valueItem->setData(Qt::UserRole + 1, row.provenance);
	valueItem->setData(Qt::UserRole + 2, row.needsReview);
	QString owner = m_sceneIdOwners.value(row.value);
	if (owner.isEmpty()) owner = m_baseOwners.value(row.ref);
	valueItem->setData(Qt::UserRole + 3, owner);
	valueItem->setData(kOriginalValueRole, row.value);
	valueItem->setData(kOriginalRefRole, row.ref);
	valueItem->setData(kBaselineRowRole, baseline);
	m_table->setItem(r, 0, valueItem);

	auto* combo = new ExplicitSelectionComboBox(m_table);
	combo->setToolTip(QStringLiteral(
		"Click to open and explicitly select a CompatibilityBase. Mouse-wheel scrolling does not edit this value."));
	combo->addItem(QStringLiteral("×  No compatibility"), QString());
	for (const QString& base : m_mintedBases) {
		combo->addItem(base, base);
	}
	const int idx = combo->findData(row.ref);
	if (idx >= 0) {
		combo->setCurrentIndex(idx);
	} else if (!row.ref.isEmpty()) {
		combo->addItem(row.ref, row.ref);
		combo->setCurrentIndex(combo->count() - 1);
	}
	m_table->setCellWidget(r, 1, combo);
	connect(combo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, combo]() {
		for (int row = 0; row < m_table->rowCount(); ++row) {
			if (m_table->cellWidget(row, 1) == combo) {
				updateRowChangeState(row);
				updateSummary();
				break;
			}
		}
	});

	auto* confItem = new QTableWidgetItem(tmbi::confidenceLabel(row.confidence));
	confItem->setFlags(confItem->flags() & ~Qt::ItemIsEditable);
	m_table->setItem(r, 2, confItem);

	auto* reviewItem =
		new QTableWidgetItem(row.needsReview ? QStringLiteral("yes") : QStringLiteral(""));
	reviewItem->setFlags(reviewItem->flags() & ~Qt::ItemIsEditable);
	if (row.needsReview) {
		reviewItem->setBackground(QColor(255, 230, 160));
	}
	reviewItem->setData(kOriginalReviewTextRole, reviewItem->text());
	m_table->setItem(r, 3, reviewItem);
	updateRowChangeState(r);
}

void SceneIdEditorDialog::updateRowChangeState(int row)
{
	if (row < 0 || row >= m_table->rowCount()) return;
	auto* valueItem = m_table->item(row, 0);
	auto* reviewItem = m_table->item(row, 3);
	auto* combo = qobject_cast<QComboBox*>(m_table->cellWidget(row, 1));
	if (!valueItem || !reviewItem || !combo) return;
	const QSignalBlocker blocker(m_table);
	const bool baseline = valueItem->data(kBaselineRowRole).toBool();
	const bool changed = !baseline
		|| valueItem->text().trimmed() != valueItem->data(kOriginalValueRole).toString().trimmed()
		|| combo->currentData().toString().trimmed()
			!= valueItem->data(kOriginalRefRole).toString().trimmed();
	for (int column = 0; column < m_table->columnCount(); ++column) {
		if (auto* item = m_table->item(row, column)) {
			if (changed) {
				item->setBackground(QColor(255, 225, 145));
			} else if (column == 3
					   && reviewItem->data(kOriginalReviewTextRole).toString()
						  == QLatin1String("yes")) {
				item->setBackground(QColor(255, 230, 160));
			} else {
				item->setBackground(QBrush());
			}
			QFont font = item->font();
			font.setBold(changed);
			item->setFont(font);
		}
	}
	combo->setStyleSheet(changed
		? QStringLiteral("QComboBox { border: 2px solid #c07800; font-weight: bold; }")
		: QString());
	const QString originalReview = reviewItem->data(kOriginalReviewTextRole).toString();
	const QString state = baseline ? QStringLiteral("CHANGED") : QStringLiteral("ADDED");
	reviewItem->setText(changed
		? (originalReview.isEmpty() ? state : originalReview + QStringLiteral(" \u00B7 ") + state)
		: originalReview);
	reviewItem->setToolTip(changed
		? QStringLiteral("This mapping differs from the loaded verified set.") : QString());
}

void SceneIdEditorDialog::changeCounts(int* added, int* edited, int* removed) const
{
	int addCount = 0;
	int editCount = 0;
	int baselinePresent = 0;
	for (int row = 0; row < m_table->rowCount(); ++row) {
		const auto* valueItem = m_table->item(row, 0);
		const auto* combo = qobject_cast<QComboBox*>(m_table->cellWidget(row, 1));
		if (!valueItem || !combo) continue;
		const bool baseline = valueItem->data(kBaselineRowRole).toBool();
		if (!baseline) {
			++addCount;
			continue;
		}
		++baselinePresent;
		if (valueItem->text().trimmed() != valueItem->data(kOriginalValueRole).toString().trimmed()
			|| combo->currentData().toString().trimmed()
				!= valueItem->data(kOriginalRefRole).toString().trimmed()) {
			++editCount;
		}
	}
	if (added) *added = addCount;
	if (edited) *edited = editCount;
	if (removed) *removed = qMax(0, m_originalRowCount - baselinePresent);
}

void SceneIdEditorDialog::removeSelectedRows()
{
	QVector<int> rows;
	for (const QModelIndex& index : m_table->selectionModel()->selectedRows()) {
		rows.append(index.row());
	}
	std::sort(rows.begin(), rows.end(), std::greater<int>());
	for (int row : rows) {
		m_table->removeRow(row);
	}
	updateSummary();
}

void SceneIdEditorDialog::useSelectedCandidate()
{
	const auto selected = m_candidateTree->selectedItems();
	if (selected.size() != 1) {
		return;
	}
	const QString sceneId = selected.first()->data(0, Qt::UserRole).toString();
	const QString base = selected.first()->data(0, Qt::UserRole + 1).toString();
	const QString selectedLoader = selected.first()->data(0, Qt::UserRole + 2).toString();
	if (sceneId.isEmpty() || base.isEmpty()) {
		return;
	}

	// A Scene ID can resolve to only one package base. Reusing a candidate is
	// therefore an explicit reassignment of the existing verified row, and it
	// also transfers defining loader ownership to the selected loader.
	for (int r = 0; r < m_table->rowCount(); ++r) {
		if (m_table->item(r, 0) && m_table->item(r, 0)->text().trimmed() == sceneId) {
			if (auto* combo = qobject_cast<QComboBox*>(m_table->cellWidget(r, 1))) {
				const int idx = combo->findData(base);
				if (idx >= 0) {
					combo->setCurrentIndex(idx);
				}
			}
			if (!selectedLoader.isEmpty()) {
				m_table->item(r, 0)->setData(Qt::UserRole + 3, selectedLoader);
			}
			m_table->setCurrentCell(r, 0);
			m_table->scrollToItem(m_table->item(r, 0));
			return;
		}
	}

	tmbi::ObjectCompatibilityDraft row;
	row.value = sceneId;
	row.ref = base;
	row.confidence = tmbi::confidenceRank(QStringLiteral("medium"));
	row.provenance = QStringLiteral("context_root.operator_create");
	row.needsReview = true;
	appendRow(row, false);
	if (!selectedLoader.isEmpty()) {
		m_table->item(m_table->rowCount() - 1, 0)->setData(Qt::UserRole + 3, selectedLoader);
	}
	m_table->setCurrentCell(m_table->rowCount() - 1, 0);
	m_table->scrollToItem(m_table->item(m_table->rowCount() - 1, 0));
	updateSummary();
}

QVector<tmbi::ObjectCompatibilityDraft> SceneIdEditorDialog::confirmedPairs() const
{
	QVector<tmbi::ObjectCompatibilityDraft> out;
	for (int r = 0; r < m_table->rowCount(); ++r) {
		tmbi::ObjectCompatibilityDraft row;
		const QTableWidgetItem* valueItem = m_table->item(r, 0);
		row.value = valueItem ? valueItem->text().trimmed() : QString();
		row.confidence = valueItem ? valueItem->data(Qt::UserRole).toLongLong() : 0;
		row.provenance = valueItem ? valueItem->data(Qt::UserRole + 1).toString() : QString();
		if (auto* combo = qobject_cast<QComboBox*>(m_table->cellWidget(r, 1))) {
			row.ref = combo->currentData().toString().trimmed();
		}
		if (row.ref.isEmpty()) {
			continue; // explicit × / None: no verified pair
		}
		row.needsReview = false;
		if (row.provenance == QLatin1String("context_root.operator_create")) {
			row.provenance = QStringLiteral("context_root.operator_create");
		} else {
			row.provenance = QStringLiteral("context_root.operator_confirm");
		}
		out.append(row);
	}
	return out;
}

QHash<QString, QString> SceneIdEditorDialog::confirmedBaseAssignments() const
{
	QHash<QString, QString> out;
	for (int r = 0; r < m_table->rowCount(); ++r) {
		const auto* valueItem = m_table->item(r, 0);
		const auto* combo = qobject_cast<QComboBox*>(m_table->cellWidget(r, 1));
		if (!valueItem || !combo) continue;
		const QString ref = combo->currentData().toString().trimmed();
		if (ref.isEmpty()) continue;
		const QString owner = valueItem->data(Qt::UserRole + 3).toString();
		if (!owner.isEmpty()) {
			out.insert(ref, owner);
		}
	}
	return out;
}

QHash<QString, QStringList> SceneIdEditorDialog::explicitNoCompatibilitySceneIds() const
{
	QHash<QString, QStringList> out;
	for (int r = 0; r < m_table->rowCount(); ++r) {
		const auto* combo = qobject_cast<QComboBox*>(m_table->cellWidget(r, 1));
		const auto* valueItem = m_table->item(r, 0);
		if (!combo || !valueItem || !combo->currentData().toString().trimmed().isEmpty()) {
			continue;
		}
		const QString owner = valueItem->data(Qt::UserRole + 3).toString();
		const QString sceneId = valueItem->text().trimmed();
		if (!owner.isEmpty() && !sceneId.isEmpty() && !out[owner].contains(sceneId)) {
			out[owner].append(sceneId);
		}
	}
	return out;
}

void SceneIdEditorDialog::accept()
{
	const auto pairs = confirmedPairs();
	if (pairs.isEmpty()) {
		if (QMessageBox::question(
				this,
				QStringLiteral("Confirm empty mapping set"),
				QStringLiteral("Continue with no package CompatibilityBase ↔ Scene ID mappings? "
							   "This intentionally clears all proposed pairs."),
				QMessageBox::Yes | QMessageBox::No,
				QMessageBox::No)
			!= QMessageBox::Yes) {
			return;
		}
		QSettings settings(QStringLiteral("TurboMetaBot"), QStringLiteral("Injector"));
		settings.setValue(QStringLiteral("scene_id_editor/geometry"), saveGeometry());
		QDialog::accept();
		return;
	}

	QSet<QString> seenValues;
	for (int r = 0; r < pairs.size(); ++r) {
		const auto& pair = pairs.at(r);
		if (pair.value.isEmpty() || pair.ref.isEmpty()) {
			QMessageBox::warning(this,
							 QStringLiteral("Incomplete mapping"),
							 QStringLiteral("Row %1 requires both a Scene ID and CompatibilityBase.")
								 .arg(r + 1));
			return;
		}
		if (!m_mintedBases.contains(pair.ref)) {
			QMessageBox::warning(this,
							 QStringLiteral("Unknown CompatibilityBase"),
							 QStringLiteral("Row %1 references a base that is not defined by this package.")
								 .arg(r + 1));
			return;
		}
		if (seenValues.contains(pair.value)) {
			QMessageBox::warning(this,
							 QStringLiteral("Duplicate Scene ID"),
							 QStringLiteral("Scene ID in row %1 is already mapped.").arg(r + 1));
			return;
		}
		seenValues.insert(pair.value);
	}
	int added = 0;
	int edited = 0;
	int removed = 0;
	changeCounts(&added, &edited, &removed);
	if (added + edited + removed > 0
		&& QMessageBox::question(
				this,
				QStringLiteral("Confirm mapping changes"),
				QStringLiteral(
					"Continue will replace the verified mapping set with these explicit changes:\n\n"
					"Added: %1\nEdited: %2\nRemoved: %3\n\nContinue with these changes?")
					.arg(added)
					.arg(edited)
					.arg(removed),
				QMessageBox::Yes | QMessageBox::No,
				QMessageBox::No)
			!= QMessageBox::Yes) {
		return;
	}
	QSettings settings(QStringLiteral("TurboMetaBot"), QStringLiteral("Injector"));
	settings.setValue(QStringLiteral("scene_id_editor/geometry"), saveGeometry());
	QDialog::accept();
}

void SceneIdEditorDialog::reject()
{
	QSettings settings(QStringLiteral("TurboMetaBot"), QStringLiteral("Injector"));
	settings.setValue(QStringLiteral("scene_id_editor/geometry"), saveGeometry());
	QDialog::reject();
}
