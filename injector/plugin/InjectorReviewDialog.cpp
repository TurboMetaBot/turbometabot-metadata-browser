#include "InjectorReviewDialog.h"

#include "InjectorAssetGalleryDelegate.h"
#include "InjectorAssetGalleryListDelegate.h"
#include "InjectorAssetGalleryModel.h"
#include "InjectorCategoryPaths.h"
#include "InjectorCategoryTreeDialog.h"
#include "InjectorCompatibilityPaths.h"
#include "InjectorCompatibilityTreeDialog.h"
#include "InjectorContentTypePaths.h"
#include "InjectorGalleryFilterProxy.h"
#include "InjectorInstanceRegistry.h"
#include "InjectorPathBrowseDialog.h"
#include "InjectorTagListEditor.h"
#include "TmbiDiagTrace.h"
#include "version.h"

#include "dzapp.h"
#include "dzmainwindow.h"

#include "tmbi/IpcConstants.h"
#include "tmbi/MetadataModel.h"
#include "tmbi/Telemetry.h"

#include <QAbstractItemView>
#include <QButtonGroup>
#include <QCheckBox>
#include <QCloseEvent>
#include <QCompleter>
#include <QEvent>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QItemSelection>
#include <QItemSelectionModel>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QLocalSocket>
#include <QMap>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QStringListModel>
#include <QScrollBar>
#include <QSet>
#include <QSplitter>
#include <QStackedWidget>
#include <QTreeView>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

static QWidget* resolveDialogParent(QWidget* requested)
{
	if (requested) {
		return requested;
	}
	if (dzApp) {
		if (DzMainWindow* mainWin = dzApp->getInterface()) {
			return mainWin;
		}
	}
	return nullptr;
}

InjectorReviewDialog::InjectorReviewDialog(QWidget* parent)
	: QDialog(resolveDialogParent(parent))
{
	setObjectName(QStringLiteral("InjectorReviewDialog"));
	setWindowTitle(QStringLiteral("TurboMetaBot Injector — Review"));

	// Operator keeps working in Studio while reviewing: never modal, and never
	// the window whose close quits the host.
	setModal(false);
	setAttribute(Qt::WA_QuitOnClose, false);
	setAttribute(Qt::WA_DeleteOnClose, false);
	setWindowFlags(defaultReviewWindowFlags());
	resize(1280, 720);
	setMinimumSize(900, 520);

	auto* layout = new QVBoxLayout(this);

	m_statusLabel = new QLabel(this);
	m_statusLabel->setWordWrap(true);
	layout->addWidget(m_statusLabel);

	m_productLabel = new QLabel(this);
	m_productLabel->setWordWrap(true);
	layout->addWidget(m_productLabel);

	auto* splitter = new QSplitter(Qt::Horizontal, this);

	// Folder + gallery share one select-mode chrome ring (TMBI-112/113).
	m_selectPane = new QWidget(splitter);
	m_selectPane->setObjectName(QStringLiteral("tmbiSelectPane"));
	auto* selectLayout = new QHBoxLayout(m_selectPane);
	selectLayout->setContentsMargins(3, 3, 3, 3);
	selectLayout->setSpacing(0);
	auto* explorerSplitter = new QSplitter(Qt::Horizontal, m_selectPane);

	m_folderPane = new QWidget(explorerSplitter);
	auto* folderLayout = new QVBoxLayout(m_folderPane);
	folderLayout->setContentsMargins(4, 4, 4, 4);
	auto* folderTitle = new QLabel(QStringLiteral("Content /"), m_folderPane);
	folderTitle->setToolTip(
		QStringLiteral("Folders under Content/. Select All assets or a folder to filter the gallery."));
	folderLayout->addWidget(folderTitle);
	m_folderTree = new QTreeWidget(m_folderPane);
	m_folderTree->setHeaderHidden(true);
	m_folderTree->setUniformRowHeights(true);
	m_folderTree->setSelectionMode(QAbstractItemView::SingleSelection);
	m_folderTree->setMinimumWidth(160);
	folderLayout->addWidget(m_folderTree, 1);
	m_includeSubfoldersCheck = new QCheckBox(QStringLiteral("Include subfolders"), m_folderPane);
	m_includeSubfoldersCheck->setChecked(true);
	m_includeSubfoldersCheck->setToolTip(
		QStringLiteral("When checked, selected folder includes assets in nested folders."));
	folderLayout->addWidget(m_includeSubfoldersCheck);

	m_galleryPane = new QWidget(explorerSplitter);
	auto* galleryLayout = new QVBoxLayout(m_galleryPane);
	galleryLayout->setContentsMargins(4, 4, 4, 4);

	auto* selectionBar = new QHBoxLayout();
	m_selectAllButton = new QPushButton(QStringLiteral("Select All"), m_galleryPane);
	m_selectNoneButton = new QPushButton(QStringLiteral("Select None"), m_galleryPane);
	m_invertSelectionButton = new QPushButton(QStringLiteral("Invert"), m_galleryPane);
	m_selectAllButton->setAutoDefault(false);
	m_selectAllButton->setDefault(false);
	m_selectNoneButton->setAutoDefault(false);
	m_selectNoneButton->setDefault(false);
	m_invertSelectionButton->setAutoDefault(false);
	m_invertSelectionButton->setDefault(false);
	m_selectAllButton->setToolTip(QStringLiteral("Select every currently visible gallery row"));
	m_selectNoneButton->setToolTip(QStringLiteral("Clear selection on visible gallery rows"));
	m_invertSelectionButton->setToolTip(
		QStringLiteral("Invert selection on currently visible gallery rows"));
	m_tileModeButton = new QPushButton(QStringLiteral("Tiles"), m_galleryPane);
	m_listModeButton = new QPushButton(QStringLiteral("List"), m_galleryPane);
	m_tileModeButton->setCheckable(true);
	m_listModeButton->setCheckable(true);
	m_tileModeButton->setChecked(true);
	m_tileModeButton->setToolTip(
		QStringLiteral("Thumbnail tile view — right-click to sort"));
	m_listModeButton->setToolTip(QStringLiteral("Explorer list view with sortable columns"));
	auto* modeGroup = new QButtonGroup(m_galleryPane);
	modeGroup->setExclusive(true);
	modeGroup->addButton(m_tileModeButton);
	modeGroup->addButton(m_listModeButton);
	m_selectionCountLabel = new QLabel(QStringLiteral("0 selected"), m_galleryPane);
	selectionBar->addWidget(m_selectAllButton);
	selectionBar->addWidget(m_selectNoneButton);
	selectionBar->addWidget(m_invertSelectionButton);
	selectionBar->addSpacing(12);
	selectionBar->addWidget(m_tileModeButton);
	selectionBar->addWidget(m_listModeButton);
	selectionBar->addStretch(1);
	selectionBar->addWidget(m_selectionCountLabel);
	galleryLayout->addLayout(selectionBar);

	m_galleryProxy = new InjectorGalleryFilterProxy(m_galleryPane);

	m_galleryStack = new QStackedWidget(m_galleryPane);

	m_tileView = new QListView(m_galleryStack);
	m_tileView->setViewMode(QListView::IconMode);
	m_tileView->setResizeMode(QListView::Adjust);
	m_tileView->setMovement(QListView::Static);
	m_tileView->setUniformItemSizes(true);
	m_tileView->setSpacing(8);
	m_tileView->setSelectionMode(QAbstractItemView::ExtendedSelection);
	m_tileView->setSelectionRectVisible(true);
	m_tileView->setContextMenuPolicy(Qt::CustomContextMenu);
	m_tileView->setModelColumn(InjectorAssetGalleryModel::NameColumn);
	m_galleryDelegate = new InjectorAssetGalleryDelegate(m_tileView);
	m_galleryDelegate->setTileSize(128);
	m_tileView->setItemDelegate(m_galleryDelegate);
	m_tileView->setModel(m_galleryProxy);
	m_galleryStack->addWidget(m_tileView);

	m_listView = new QTreeView(m_galleryStack);
	m_listView->setRootIsDecorated(false);
	m_listView->setUniformRowHeights(true);
	m_listView->setAlternatingRowColors(true);
	m_listView->setSelectionMode(QAbstractItemView::ExtendedSelection);
	m_listView->setSelectionBehavior(QAbstractItemView::SelectRows);
	m_listView->setSortingEnabled(true);
	m_listView->setAllColumnsShowFocus(true);
	m_listView->setIconSize(QSize(0, 0)); // thumbs are hover-only via list delegate
	m_listView->setModel(m_galleryProxy);
	m_listDelegate = new InjectorAssetGalleryListDelegate(m_listView);
	m_listView->setItemDelegate(m_listDelegate);
	m_listView->header()->setStretchLastSection(true);
	m_listView->header()->setSectionsClickable(true);
	m_listView->header()->setSectionResizeMode(QHeaderView::Interactive);
	m_galleryStack->addWidget(m_listView);

	galleryLayout->addWidget(m_galleryStack, 1);

	connect(m_selectAllButton, &QPushButton::clicked, this,
			&InjectorReviewDialog::onSelectAllVisible);
	connect(m_selectNoneButton, &QPushButton::clicked, this,
			&InjectorReviewDialog::onSelectNoneVisible);
	connect(m_invertSelectionButton, &QPushButton::clicked, this,
			&InjectorReviewDialog::onInvertVisibleSelection);
	connect(m_tileModeButton, &QPushButton::clicked, this, &InjectorReviewDialog::onTileViewClicked);
	connect(m_listModeButton, &QPushButton::clicked, this, &InjectorReviewDialog::onListViewClicked);
	connect(m_tileView, &QWidget::customContextMenuRequested, this,
			&InjectorReviewDialog::onTileSortContextMenu);
	connect(m_listView->header(), &QHeaderView::sortIndicatorChanged, this,
			&InjectorReviewDialog::onListSortIndicatorChanged);
	connect(m_folderTree, &QTreeWidget::itemSelectionChanged, this,
			&InjectorReviewDialog::onFolderTreeSelectionChanged);
	connect(m_includeSubfoldersCheck, &QCheckBox::toggled, this,
			&InjectorReviewDialog::onIncludeSubfoldersToggled);

	explorerSplitter->addWidget(m_folderPane);
	explorerSplitter->addWidget(m_galleryPane);
	explorerSplitter->setStretchFactor(0, 1);
	explorerSplitter->setStretchFactor(1, 3);
	explorerSplitter->setSizes({200, 700});
	selectLayout->addWidget(explorerSplitter);

	auto* editPane = new QWidget(splitter);
	auto* editPaneLayout = new QVBoxLayout(editPane);
	editPaneLayout->setContentsMargins(0, 0, 0, 0);
	editPaneLayout->setSpacing(8);
	auto* editBox = new QGroupBox(QStringLiteral("Input fields"), editPane);
	m_editBox = editBox;
	editBox->setToolTip(
		QStringLiteral("Edit metadata here. While dirty, selection is frozen until Save or Discard."));
	auto* form = new QFormLayout(editBox);

	m_pathLabel = new QLabel(editBox);
	m_pathLabel->setWordWrap(true);
	m_pathLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
	form->addRow(QStringLiteral("Path"), m_pathLabel);

	m_confidenceLabel = new QLabel(editBox);
	form->addRow(QStringLiteral("Confidence"), m_confidenceLabel);

	// Editable field sections: label + controls inside one chrome target (TMBI-114/115).
	const auto makeFieldSection = [editBox](const QString& title, const QString& objectName,
											QWidget* body) -> QWidget* {
		auto* section = new QWidget(editBox);
		section->setObjectName(objectName);
		section->setAttribute(Qt::WA_StyledBackground, true);
		auto* lay = new QVBoxLayout(section);
		lay->setContentsMargins(8, 6, 8, 6);
		lay->setSpacing(4);
		auto* label = new QLabel(title, section);
		QFont titleFont = label->font();
		titleFont.setBold(true);
		label->setFont(titleFont);
		lay->addWidget(label);
		lay->addWidget(body);
		return section;
	};

	auto* contentTypeRow = new QWidget(editBox);
	auto* contentTypeLay = new QHBoxLayout(contentTypeRow);
	contentTypeLay->setContentsMargins(0, 0, 0, 0);
	contentTypeLay->setSpacing(4);
	m_contentTypeEdit = new QLineEdit(contentTypeRow);
	m_contentTypeBrowseButton = new QPushButton(QStringLiteral("…"), contentTypeRow);
	m_contentTypeBrowseButton->setFixedWidth(28);
	m_contentTypeBrowseButton->setToolTip(QStringLiteral("Browse ContentType tree"));
	contentTypeLay->addWidget(m_contentTypeEdit, 1);
	contentTypeLay->addWidget(m_contentTypeBrowseButton);
	m_contentTypeCompletionModel = new QStringListModel(this);
	m_contentTypeCompleter = new QCompleter(m_contentTypeCompletionModel, this);
	m_contentTypeCompleter->setCaseSensitivity(Qt::CaseInsensitive);
	m_contentTypeCompleter->setFilterMode(Qt::MatchContains);
	m_contentTypeCompleter->setCompletionMode(QCompleter::PopupCompletion);
	m_contentTypeCompleter->setMaxVisibleItems(16);
	m_contentTypeEdit->setCompleter(m_contentTypeCompleter);
	m_contentTypeSection = makeFieldSection(QStringLiteral("ContentType"),
											QStringLiteral("tmbiContentTypeSection"),
											contentTypeRow);
	form->addRow(m_contentTypeSection);

	m_categoriesEdit = new InjectorTagListEditor(editBox);
	m_categoriesEdit->setBrowseVisible(true);
	m_categoriesSection = makeFieldSection(QStringLiteral("Categories"),
										   QStringLiteral("tmbiCategoriesSection"),
										   m_categoriesEdit);
	form->addRow(m_categoriesSection);

	m_compatibilitiesEdit = new InjectorTagListEditor(editBox);
	m_compatibilitiesEdit->setBrowseVisible(true);
	m_compatibilitiesEdit->addLineEdit()->setPlaceholderText(QStringLiteral("Add compatibility…"));
	m_compatibilitiesSection = makeFieldSection(QStringLiteral("Compatibilities"),
												QStringLiteral("tmbiCompatibilitiesSection"),
												m_compatibilitiesEdit);
	form->addRow(m_compatibilitiesSection);

	m_provenanceLabel = new QLabel(editBox);
	m_provenanceLabel->setWordWrap(true);
	m_provenanceLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
	form->addRow(QStringLiteral("Provenance"), m_provenanceLabel);

	m_conflictsLabel = new QLabel(editBox);
	m_conflictsLabel->setWordWrap(true);
	m_conflictsLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
	form->addRow(QStringLiteral("Conflicts"), m_conflictsLabel);

	m_saveButton = new QPushButton(QStringLiteral("Save"), editBox);
	m_saveButton->setEnabled(false);
	m_saveButton->setToolTip(
		QStringLiteral("Commit the locked field onto all currently selected assets"));
	connect(m_saveButton, &QPushButton::clicked, this, &InjectorReviewDialog::onSaveClicked);
	form->addRow(QString(), m_saveButton);
	editPaneLayout->addWidget(editBox, 1);

	auto* sceneIdBox = new QGroupBox(QStringLiteral("Scene ID metadata — managed in app"), editPane);
	auto* sceneIdForm = new QFormLayout(sceneIdBox);
	m_compatBaseEdit = new QLineEdit(sceneIdBox);
	m_compatBaseEdit->setReadOnly(true);
	m_compatBaseEdit->setFocusPolicy(Qt::StrongFocus);
	m_compatBaseEdit->setAccessibleName(
		QStringLiteral("CompatibilityBase, read only, managed in Scene ID editor"));
	m_compatBaseEdit->setToolTip(
		QStringLiteral("Select and copy this value here. Edit it in the Injector app's Scene ID editor."));
	sceneIdForm->addRow(QStringLiteral("CompatibilityBase"), m_compatBaseEdit);
	editPaneLayout->addWidget(sceneIdBox);
	m_saveTimeoutTimer = new QTimer(this);
	m_saveTimeoutTimer->setSingleShot(true);
	m_saveTimeoutTimer->setInterval(15000);
	connect(m_saveTimeoutTimer, &QTimer::timeout, this, [this]() {
		if (m_shuttingDown || !m_saveInFlight) {
			return;
		}
		tmbiTelemetryLog(QStringLiteral("save.timeout"),
			QStringLiteral("session=%1 request=%2 batch=%3 attempt=%4 ui_result=timeout")
				.arg(m_draft.sessionId(), m_pendingSaveRequestId,
					 m_pendingEditBatchId, m_pendingSaveAttemptId));
		m_saveInFlight = false;
		if (m_lockToRestoreAfterFailedSave != EditLock::None) {
			m_editLock = m_lockToRestoreAfterFailedSave;
			m_lockToRestoreAfterFailedSave = EditLock::None;
			applyEditLockUi();
		}
		setDirty(true);
		m_pendingSaveRequestId.clear();
		m_pendingEditBatchId.clear();
		m_pendingSaveAttemptId.clear();
		setStatus(QStringLiteral("Save timed out without an acknowledgement. Edit remains unsaved."));
	});

	splitter->addWidget(m_selectPane);
	splitter->addWidget(editPane);
	splitter->setStretchFactor(0, 4);
	splitter->setStretchFactor(1, 2);
	splitter->setSizes({900, 380});
	layout->addWidget(splitter, 1);

	m_connectButton = new QPushButton(QStringLiteral("Connect to Injector app"), this);
	connect(m_connectButton, &QPushButton::clicked, this, &InjectorReviewDialog::connectToApp);
	layout->addWidget(m_connectButton);

	m_refreshButton = new QPushButton(QStringLiteral("Refresh sessions"), this);
	m_refreshButton->setEnabled(false);
	connect(m_refreshButton, &QPushButton::clicked, this, &InjectorReviewDialog::requestListSessions);
	layout->addWidget(m_refreshButton);

	connect(m_contentTypeEdit, &QLineEdit::textEdited, this, &InjectorReviewDialog::onScalarEdited);
	connect(m_contentTypeCompleter, QOverload<const QString&>::of(&QCompleter::activated), this,
			[this](const QString& path) {
				if (m_shuttingDown || m_loadingEditPanel || !m_contentTypeEdit) {
					return;
				}
				m_contentTypeEdit->setText(path);
				onScalarEdited();
			});
	connect(m_categoriesEdit, &InjectorTagListEditor::pendingChanged, this,
			&InjectorReviewDialog::onTagPendingChanged);
	connect(m_compatibilitiesEdit, &InjectorTagListEditor::pendingChanged, this,
			&InjectorReviewDialog::onTagPendingChanged);
	connect(m_categoriesEdit, &InjectorTagListEditor::editFocusRequested, this, [this]() {
		queueEditLock(EditLock::Categories);
	});
	connect(m_categoriesEdit, &InjectorTagListEditor::browseRequested, this,
			&InjectorReviewDialog::onCategoriesBrowseRequested);
	connect(m_compatibilitiesEdit, &InjectorTagListEditor::editFocusRequested, this, [this]() {
		queueEditLock(EditLock::Compatibilities);
	});
	connect(m_compatibilitiesEdit, &InjectorTagListEditor::browseRequested, this,
			&InjectorReviewDialog::onCompatibilitiesBrowseRequested);
	connect(m_contentTypeBrowseButton, &QPushButton::clicked, this,
			&InjectorReviewDialog::onContentTypeBrowseRequested);
	// Typing in Add path must lock + dirty immediately (FocusIn alone is not enough —
	// compose text is not pending until Add). Sync lock so chrome/freeze engage on first key.
	connect(m_categoriesEdit->addLineEdit(), &QLineEdit::textEdited, this, [this]() {
		if (m_shuttingDown || m_loadingEditPanel || m_selectedRelativePaths.isEmpty()) {
			return;
		}
		ensureCategoryCompletionPaths();
		requestEditLock(EditLock::Categories);
		refreshDirtyState();
	});
	connect(m_compatibilitiesEdit->addLineEdit(), &QLineEdit::textEdited, this, [this]() {
		if (m_shuttingDown || m_loadingEditPanel || m_selectedRelativePaths.isEmpty()) {
			return;
		}
		requestEditLock(EditLock::Compatibilities);
		refreshDirtyState();
	});
	m_contentTypeEdit->installEventFilter(this);

	m_socket = new QLocalSocket(this);
	connect(m_socket, &QLocalSocket::connected, this, &InjectorReviewDialog::onSocketConnected);
	connect(m_socket, &QLocalSocket::disconnected, this, &InjectorReviewDialog::onSocketDisconnected);
	connect(m_socket, &QLocalSocket::errorOccurred, this, &InjectorReviewDialog::onSocketError);
	connect(m_socket, &QLocalSocket::readyRead, this, &InjectorReviewDialog::onSocketReadyRead);

	InjectorInstanceRegistry::instance().registerDialog(this);

	if (dzApp) {
		dzApp->log(QStringLiteral("[TMBI Lifetime] dialog.created | dlg=%1")
					   .arg(quintptr(this), 0, 16),
				   QStringLiteral("TurboMetaBotInjector"));
	}
	tmbiDiagTraceDialog(this, QStringLiteral("dialog.created"));

	clearEditPanel();
	updateModeChrome();
	setStatus(QStringLiteral("Not connected. Start the TurboMetaBot Injector app, open a zip, then connect."));
}

InjectorReviewDialog::~InjectorReviewDialog()
{
	m_shuttingDown = true;
	releaseGalleryModel();
	releaseSocket();
	InjectorInstanceRegistry::instance().unregisterDialog(this);
	if (dzApp) {
		dzApp->log(QStringLiteral("[TMBI Lifetime] dialog.destroyed | dlg=%1")
					   .arg(quintptr(this), 0, 16),
				   QStringLiteral("TurboMetaBotInjector"));
	}
	tmbiDiagTraceDialog(this, QStringLiteral("dialog.destroyed"));
}

Qt::WindowFlags InjectorReviewDialog::defaultReviewWindowFlags() const
{
	return Qt::Window | Qt::WindowTitleHint | Qt::WindowCloseButtonHint
		| Qt::WindowMinimizeButtonHint | Qt::WindowMaximizeButtonHint;
}

bool InjectorReviewDialog::isOpenReviewInstance() const
{
	return !m_shuttingDown && isVisible();
}

QString InjectorReviewDialog::diagnosticTraceContext() const
{
	const QString socketState = m_socket ? QString::number(static_cast<int>(m_socket->state()))
										 : QStringLiteral("null");
	return QStringLiteral("dlg=%1 visible=%2 shutdown=%3 sock=%4 handshake=%5 submit=%6 closeIntent=%7")
		.arg(QString::number(quintptr(this), 16),
			 isVisible() ? QStringLiteral("yes") : QStringLiteral("no"),
			 m_shuttingDown ? QStringLiteral("yes") : QStringLiteral("no"),
			 socketState,
			 m_handshakeOk ? QStringLiteral("yes") : QStringLiteral("no"),
			 m_submitInFlight ? QStringLiteral("yes") : QStringLiteral("no"),
			 QString::number(static_cast<int>(m_closeIntent)));
}

void InjectorReviewDialog::showReview()
{
	if (m_shuttingDown) {
		return;
	}
	if (isMinimized()) {
		showNormal();
	} else {
		show();
	}
	raise();
	activateWindow();
}

void InjectorReviewDialog::closeReview()
{
	requestReviewClose();
}

void InjectorReviewDialog::closeEvent(QCloseEvent* event)
{
	if (InjectorInstanceRegistry::instance().isApplicationShuttingDown()) {
		event->accept();
		return;
	}

	event->ignore();
	requestReviewClose();
}

void InjectorReviewDialog::reject()
{
	// TMBI-105: QDialog maps Esc → reject(). Must not close or submit the review window.
	// Title-bar close goes through closeEvent → requestReviewClose.
	if (m_shuttingDown || InjectorInstanceRegistry::instance().isApplicationShuttingDown()) {
		QDialog::reject();
	}
}

void InjectorReviewDialog::requestReviewClose()
{
	if (m_shuttingDown) {
		return;
	}
	// Studio exit: never an implicit submit (TMBI-44 / PLUGIN_LIFETIME).
	if (InjectorInstanceRegistry::instance().isApplicationShuttingDown()) {
		m_closeIntent = CloseIntent::None;
		shutdownReviewWindow();
		return;
	}
	if (m_submitInFlight || m_closeIntent != CloseIntent::None) {
		tmbiProductLog(QStringLiteral("ipc.submit.skip"),
					   QStringLiteral("already in flight or pending close"));
		return;
	}

	// Not connected / no session: just tear down.
	if (!m_handshakeOk || m_draft.sessionId().isEmpty() || !m_socket
		|| m_socket->state() != QLocalSocket::ConnectedState) {
		tmbiProductLog(QStringLiteral("ipc.submit.skip"),
					   QStringLiteral("no live session — close without submit"));
		shutdownReviewWindow();
		return;
	}

	if (m_dirty) {
		if (!promptCloseWithDirtyEdits()) {
			return;
		}
		if (m_closeIntent == CloseIntent::SubmitAfterSave) {
			if (m_saveInFlight) {
				setStatus(QStringLiteral("Saving before submit…"));
				return;
			}
			onSaveClicked();
			if (!m_saveInFlight && m_closeIntent == CloseIntent::SubmitAfterSave) {
				// Save was skipped (nothing to send) — still submit.
				beginSubmitAndClose();
			}
			return;
		}
	}

	beginSubmitAndClose();
}

bool InjectorReviewDialog::promptCloseWithDirtyEdits()
{
	QMessageBox box(this);
	box.setWindowTitle(QStringLiteral("Unsaved edits"));
	box.setText(QStringLiteral("You have unsaved metadata edits."));
	box.setInformativeText(QStringLiteral("Closing submits the review to the Injector app."));
	auto* saveSubmit = box.addButton(QStringLiteral("Save & submit"), QMessageBox::AcceptRole);
	auto* discardSubmit = box.addButton(QStringLiteral("Discard & submit"), QMessageBox::DestructiveRole);
	box.addButton(QMessageBox::Cancel);
	box.setDefaultButton(saveSubmit);
	box.exec();
	if (box.clickedButton() == saveSubmit) {
		m_closeIntent = CloseIntent::SubmitAfterSave;
		tmbiProductLog(QStringLiteral("ipc.submit.intent"), QStringLiteral("save_and_submit"));
		return true;
	}
	if (box.clickedButton() == discardSubmit) {
		setDirty(false);
		m_closeIntent = CloseIntent::SubmitNow;
		tmbiProductLog(QStringLiteral("ipc.submit.intent"), QStringLiteral("discard_and_submit"));
		return true;
	}
	m_closeIntent = CloseIntent::None;
	tmbiDiagTraceDialog(this, QStringLiteral("ipc.submit.cancel"));
	return false;
}

void InjectorReviewDialog::beginSubmitAndClose()
{
	m_closeIntent = CloseIntent::SubmitNow;
	m_pendingSkips.clear();
	QVector<tmbi::AttentionFinding> skips;
	if (!promptAttentionBeforeSubmit(&skips)) {
		m_closeIntent = CloseIntent::None;
		return;
	}
	m_pendingSkips = skips;
	sendSubmitReview();
}

bool InjectorReviewDialog::promptAttentionBeforeSubmit(QVector<tmbi::AttentionFinding>* outSkips)
{
	if (outSkips) {
		outSkips->clear();
	}
	// Ensure panel edits are reflected in the draft used for evaluation.
	if (m_dirty) {
		DirtyFieldPatch patch;
		if (buildDirtyPatch(&patch)) {
			applyDirtyPatchToLocalDraft(m_selectedRelativePaths, patch);
		}
	}

	const QVector<tmbi::AttentionFinding> all =
		tmbi::evaluateSessionAttention(m_draft, m_attentionRules);
	const QVector<tmbi::AttentionFinding> action = tmbi::attentionFindingsNeedingAction(all);
	if (action.isEmpty()) {
		tmbiProductLog(QStringLiteral("ipc.submit.attention"),
					   QStringLiteral("none — clean submit"));
		return true;
	}

	int red = 0;
	int yellow = 0;
	QStringList samples;
	for (const tmbi::AttentionFinding& f : action) {
		if (f.severity == tmbi::AttentionSeverity::Red) {
			++red;
		} else if (f.severity == tmbi::AttentionSeverity::Yellow) {
			++yellow;
		}
		if (samples.size() < 8) {
			samples.append(QStringLiteral("[%1] %2 — %3")
							   .arg(tmbi::attentionSeverityLabel(f.severity),
									f.path,
									f.reasons.join(QStringLiteral("; "))));
		}
	}

	tmbiProductLog(QStringLiteral("ipc.submit.attention"),
				   QStringLiteral("items=%1 red=%2 yellow=%3")
					   .arg(action.size())
					   .arg(red)
					   .arg(yellow));

	QMessageBox box(this);
	box.setWindowTitle(QStringLiteral("Review attention"));
	box.setIcon(QMessageBox::Warning);
	box.setText(QStringLiteral("%1 item(s) still need attention (%2 red, %3 yellow).")
					.arg(action.size())
					.arg(red)
					.arg(yellow));
	QString info = samples.join(QLatin1Char('\n'));
	if (action.size() > samples.size()) {
		info += QStringLiteral("\n…and %1 more.").arg(action.size() - samples.size());
	}
	bool hasObjectCompat = false;
	for (const tmbi::AttentionFinding& f : action) {
		if (f.path.startsWith(QStringLiteral("objectCompat:"))) {
			hasObjectCompat = true;
			break;
		}
	}
	if (hasObjectCompat) {
		info += QStringLiteral(
			"\n\nObjectCompat / Scene ID findings are package-level mesh↔CompatibilityBase "
			"links (not a per-asset field). Confirm pairs in the Injector app Scene ID gate "
			"at ingest (TMBI-49); if the listed pairing looks correct, use Exit Anyway.");
	}
	info += QStringLiteral("\n\nYou can exit anyway; skips are recorded in the audit log.");
	box.setInformativeText(info);
	auto* submitAnyway = box.addButton(QStringLiteral("Exit Anyway"), QMessageBox::AcceptRole);
	auto* review = box.addButton(QStringLiteral("Review"), QMessageBox::RejectRole);
	box.setDefaultButton(review);
	box.exec();

	if (box.clickedButton() == submitAnyway) {
		if (outSkips) {
			*outSkips = action;
		}
		for (const tmbi::AttentionFinding& f : action) {
			tmbiProductLog(QStringLiteral("ipc.submit.skip_record"),
						   QStringLiteral("path=%1 severity=%2 reasons=%3")
							   .arg(f.path,
									tmbi::attentionSeverityLabel(f.severity),
									f.reasons.join(QStringLiteral("; "))));
		}
		tmbiProductLog(QStringLiteral("ipc.submit.intent"),
					   QStringLiteral("submit_with_skips count=%1").arg(action.size()));
		return true;
	}

	tmbiProductLog(QStringLiteral("ipc.submit.intent"), QStringLiteral("attention_review"));
	setStatus(QStringLiteral("Submit cancelled — resolve or skip attention items."));
	return false;
}

void InjectorReviewDialog::sendSubmitReview()
{
	if (m_shuttingDown || !m_handshakeOk || !m_socket
		|| m_socket->state() != QLocalSocket::ConnectedState) {
		tmbiProductLog(QStringLiteral("ipc.submit.fail"),
					   QStringLiteral("not connected — closing without submit"));
		m_closeIntent = CloseIntent::None;
		m_pendingSkips.clear();
		shutdownReviewWindow();
		return;
	}
	if (m_submitInFlight) {
		return;
	}

	QJsonObject req;
	req.insert(QStringLiteral("op"), QString::fromUtf8(tmbi::kOpSubmitReview));
	req.insert(QStringLiteral("session_id"), m_draft.sessionId());
	req.insert(QStringLiteral("base_revision"), m_draft.revision());
	if (!m_pendingSkips.isEmpty()) {
		QJsonArray skips;
		for (const tmbi::AttentionFinding& f : m_pendingSkips) {
			skips.append(f.toJson());
		}
		req.insert(QStringLiteral("skips"), skips);
	}

	m_submitInFlight = true;
	tmbiProductLog(QStringLiteral("ipc.submit.begin"),
				   QStringLiteral("session=%1 base_rev=%2 skips=%3")
					   .arg(m_draft.sessionId())
					   .arg(m_draft.revision())
					   .arg(m_pendingSkips.size()));
	if (!tmbi::Framing::writeMessage(m_socket, QJsonDocument(req).toJson(QJsonDocument::Compact))) {
		m_submitInFlight = false;
		m_closeIntent = CloseIntent::None;
		m_pendingSkips.clear();
		tmbiProductLog(QStringLiteral("ipc.submit.write.fail"));
		setStatus(QStringLiteral("Submit failed: could not write to pipe. Window kept open."));
		return;
	}
	setStatus(QStringLiteral("Submitting review (rev %1)…").arg(m_draft.revision()));
}

void InjectorReviewDialog::shutdownReviewWindow()
{
	if (m_shuttingDown) {
		return;
	}
	m_shuttingDown = true;

	const bool appShuttingDown = InjectorInstanceRegistry::instance().isApplicationShuttingDown();
	const QString reason = appShuttingDown ? QStringLiteral("appExit") : QStringLiteral("userClose");
	if (dzApp) {
		dzApp->log(QStringLiteral("[TMBI Lifetime] shutdown.begin | reason=%1 | %2")
					   .arg(reason, diagnosticTraceContext()),
				   QStringLiteral("TurboMetaBotInjector"));
	}
	tmbiDiagTraceDialog(this, QStringLiteral("shutdown.begin"),
						QStringLiteral("reason=%1").arg(reason));

	m_dirty = false;
	m_saveInFlight = false;
	m_submitInFlight = false;
	m_closeIntent = CloseIntent::None;

	releaseGalleryModel();
	releaseSocket();

	hide();
	setAttribute(Qt::WA_DontShowOnScreen, true);
	setParent(nullptr);

	InjectorInstanceRegistry::instance().unregisterDialog(this);

	if (!appShuttingDown) {
		deleteLater();
	}

	tmbiDiagTraceDialog(this, QStringLiteral("shutdown.done"));
}

void InjectorReviewDialog::releaseSocket()
{
	if (!m_socket) {
		return;
	}
	disconnect(m_socket, &QLocalSocket::connected, this, &InjectorReviewDialog::onSocketConnected);
	disconnect(m_socket, &QLocalSocket::disconnected, this,
			   &InjectorReviewDialog::onSocketDisconnected);
	disconnect(m_socket, &QLocalSocket::errorOccurred, this, &InjectorReviewDialog::onSocketError);
	disconnect(m_socket, &QLocalSocket::readyRead, this, &InjectorReviewDialog::onSocketReadyRead);
	m_socket->blockSignals(true);
	if (m_socket->state() != QLocalSocket::UnconnectedState) {
		m_socket->abort();
	}

	m_handshakeOk = false;
	m_framing.reset();
}

void InjectorReviewDialog::releaseGalleryModel()
{
	InjectorAssetGalleryModel* old = m_galleryModel;
	m_galleryModel = nullptr;
	if (m_galleryProxy) {
		m_galleryProxy->setSourceModel(nullptr);
	}
	if (old) {
		if (dzApp) {
			dzApp->log(QStringLiteral("[TMBI Lifetime] gallery.model.release | rows=%1 | dlg=%2")
						   .arg(old->rowCount())
						   .arg(quintptr(this), 0, 16),
					   QStringLiteral("TurboMetaBotInjector"));
		}
		delete old;
	}
}

void InjectorReviewDialog::bindGallerySelectionModel(QAbstractItemView* view)
{
	if (!view || !view->selectionModel()) {
		return;
	}
	connect(view->selectionModel(), &QItemSelectionModel::selectionChanged, this,
			&InjectorReviewDialog::onGallerySelectionChanged, Qt::UniqueConnection);
}

QAbstractItemView* InjectorReviewDialog::activeGalleryView() const
{
	if (m_galleryStack && m_galleryStack->currentIndex() == static_cast<int>(GalleryMode::List)) {
		return m_listView;
	}
	return m_tileView;
}

void InjectorReviewDialog::setGalleryMode(GalleryMode mode)
{
	if (!m_galleryStack) {
		return;
	}
	const QStringList keep = m_selectedRelativePaths;
	m_galleryStack->setCurrentIndex(static_cast<int>(mode));
	if (m_tileModeButton) {
		m_tileModeButton->setChecked(mode == GalleryMode::Tiles);
	}
	if (m_listModeButton) {
		m_listModeButton->setChecked(mode == GalleryMode::List);
	}
	if (mode == GalleryMode::List && m_listView && m_listView->header()) {
		// Do not ResizeToContents — style/decoration measurement inflated columns/rows.
		// All columns Interactive so Path (long) can be widened; last section still stretches.
		auto* header = m_listView->header();
		header->setStretchLastSection(true);
		header->setSectionResizeMode(QHeaderView::Interactive);
		header->resizeSection(InjectorAssetGalleryModel::NameColumn, 220);
		header->resizeSection(InjectorAssetGalleryModel::PathColumn, 320);
		header->resizeSection(InjectorAssetGalleryModel::ModifiedColumn, 120);
		header->resizeSection(InjectorAssetGalleryModel::CreatedColumn, 120);
		header->resizeSection(InjectorAssetGalleryModel::SizeColumn, 80);
		header->resizeSection(InjectorAssetGalleryModel::ContentTypeColumn, 140);
		header->resizeSection(InjectorAssetGalleryModel::DufTypeColumn, 150);
		header->resizeSection(InjectorAssetGalleryModel::CompatibilityBaseColumn, 160);
		header->resizeSection(InjectorAssetGalleryModel::AttentionColumn, 80);
	}
	restoreGallerySelection(keep, true);
	tmbiDiagTraceDialog(this, QStringLiteral("gallery.mode"),
						mode == GalleryMode::List ? QStringLiteral("list")
												  : QStringLiteral("tiles"));
}

void InjectorReviewDialog::onTileViewClicked()
{
	setGalleryMode(GalleryMode::Tiles);
}

void InjectorReviewDialog::onListViewClicked()
{
	setGalleryMode(GalleryMode::List);
}

void InjectorReviewDialog::applyGallerySort(int column, Qt::SortOrder order,
											bool restoreStickySelection)
{
	if (!m_galleryProxy || column < 0 || column >= InjectorAssetGalleryModel::ColumnCount) {
		return;
	}
	const QStringList keep = m_selectedRelativePaths;
	m_suppressSortIndicatorSync = true;
	m_gallerySortColumn = column;
	m_gallerySortOrder = order;
	m_galleryProxy->sort(column, order);
	if (m_listView && m_listView->header()) {
		m_listView->header()->setSortIndicator(column, order);
	}
	m_suppressSortIndicatorSync = false;
	if (restoreStickySelection) {
		restoreGallerySelection(keep, false);
	}
	tmbiDiagTraceDialog(this, QStringLiteral("gallery.sort"),
						QStringLiteral("col=%1 order=%2")
							.arg(column)
							.arg(order == Qt::AscendingOrder ? QStringLiteral("asc")
															 : QStringLiteral("desc")));
}

void InjectorReviewDialog::onListSortIndicatorChanged(int logicalIndex, Qt::SortOrder order)
{
	if (m_suppressSortIndicatorSync || m_shuttingDown) {
		return;
	}
	m_gallerySortColumn = logicalIndex;
	m_gallerySortOrder = order;
	// Header click already sorted the proxy; keep sticky multi-select by path.
	restoreGallerySelection(m_selectedRelativePaths, false);
}

void InjectorReviewDialog::onTileSortContextMenu(const QPoint& pos)
{
	if (m_shuttingDown || !m_tileView || !m_galleryProxy) {
		return;
	}

	struct SortField {
		int column;
		const char* label;
	};
	static const SortField kFields[] = {
		{InjectorAssetGalleryModel::NameColumn, "Name"},
		{InjectorAssetGalleryModel::PathColumn, "Path"},
		{InjectorAssetGalleryModel::ModifiedColumn, "Modified"},
		{InjectorAssetGalleryModel::CreatedColumn, "Created"},
		{InjectorAssetGalleryModel::SizeColumn, "Size"},
		{InjectorAssetGalleryModel::ContentTypeColumn, "ContentType"},
		{InjectorAssetGalleryModel::DufTypeColumn, "DUF File Type"},
		{InjectorAssetGalleryModel::CompatibilityBaseColumn, "CompatibilityBase"},
		{InjectorAssetGalleryModel::AttentionColumn, "Attention"},
	};

	QMenu menu(m_tileView);
	menu.addSection(QStringLiteral("Sort by"));

	for (const SortField& field : kFields) {
		QAction* action = menu.addAction(QString::fromUtf8(field.label));
		action->setCheckable(true);
		action->setChecked(field.column == m_gallerySortColumn);
		action->setData(field.column);
	}
	menu.addSeparator();
	QAction* ascAction = menu.addAction(QStringLiteral("Ascending"));
	ascAction->setCheckable(true);
	ascAction->setChecked(m_gallerySortOrder == Qt::AscendingOrder);
	ascAction->setData(-1);
	QAction* descAction = menu.addAction(QStringLiteral("Descending"));
	descAction->setCheckable(true);
	descAction->setChecked(m_gallerySortOrder == Qt::DescendingOrder);
	descAction->setData(-2);

	QAction* chosen = menu.exec(m_tileView->viewport()->mapToGlobal(pos));
	if (!chosen) {
		return;
	}
	const int data = chosen->data().toInt();
	if (data == -1) {
		applyGallerySort(m_gallerySortColumn, Qt::AscendingOrder);
		return;
	}
	if (data == -2) {
		applyGallerySort(m_gallerySortColumn, Qt::DescendingOrder);
		return;
	}
	// Same column again → toggle order (explorer-like).
	if (data == m_gallerySortColumn) {
		applyGallerySort(data,
						 m_gallerySortOrder == Qt::AscendingOrder ? Qt::DescendingOrder
																 : Qt::AscendingOrder);
	} else {
		applyGallerySort(data, Qt::AscendingOrder);
	}
}

QTreeWidgetItem* InjectorReviewDialog::findFolderItem(QTreeWidgetItem* parent,
													  const QString& folderPath) const
{
	if (!m_folderTree) {
		return nullptr;
	}
	const int count = parent ? parent->childCount() : m_folderTree->topLevelItemCount();
	for (int i = 0; i < count; ++i) {
		QTreeWidgetItem* item = parent ? parent->child(i) : m_folderTree->topLevelItem(i);
		if (!item) {
			continue;
		}
		if (item->data(0, Qt::UserRole).toString() == folderPath) {
			return item;
		}
		if (QTreeWidgetItem* found = findFolderItem(item, folderPath)) {
			return found;
		}
	}
	return nullptr;
}

void InjectorReviewDialog::rebuildFolderTree(const QVector<tmbi::AssetDraft>& assets)
{
	if (!m_folderTree) {
		return;
	}
	const QString keepFolder = m_folderFilter;
	m_suppressFolderChange = true;
	m_folderTree->clear();

	auto* allItem = new QTreeWidgetItem(m_folderTree);
	allItem->setText(0, QStringLiteral("All assets"));
	allItem->setData(0, Qt::UserRole, QString());
	allItem->setToolTip(0, QStringLiteral("Show every inventoried asset under Content/"));

	QMap<QString, QTreeWidgetItem*> nodes;
	std::function<QTreeWidgetItem*(const QString&)> ensureFolder;
	ensureFolder = [&](const QString& folderPath) -> QTreeWidgetItem* {
		if (folderPath.isEmpty()) {
			return nullptr;
		}
		if (nodes.contains(folderPath)) {
			return nodes.value(folderPath);
		}
		const int slash = folderPath.lastIndexOf(QLatin1Char('/'));
		const QString parentPath = (slash < 0) ? QString() : folderPath.left(slash);
		const QString leaf = (slash < 0) ? folderPath : folderPath.mid(slash + 1);
		QTreeWidgetItem* parentItem = parentPath.isEmpty() ? nullptr : ensureFolder(parentPath);
		auto* item = parentItem ? new QTreeWidgetItem(parentItem)
								: new QTreeWidgetItem(m_folderTree);
		item->setText(0, leaf);
		item->setData(0, Qt::UserRole, folderPath);
		item->setToolTip(0, folderPath);
		nodes.insert(folderPath, item);
		return item;
	};

	for (const tmbi::AssetDraft& asset : assets) {
		QString dir = QFileInfo(asset.relativePath).path();
		dir.replace(QLatin1Char('\\'), QLatin1Char('/'));
		if (dir.isEmpty() || dir == QLatin1String(".")) {
			continue;
		}
		ensureFolder(dir);
	}

	m_folderTree->expandToDepth(1);

	QTreeWidgetItem* select = keepFolder.isEmpty() ? allItem : findFolderItem(nullptr, keepFolder);
	if (!select) {
		select = allItem;
		m_folderFilter.clear();
	}
	m_folderTree->setCurrentItem(select);
	m_suppressFolderChange = false;

	if (m_galleryProxy) {
		m_galleryProxy->setFolderFilter(m_folderFilter, m_includeSubfolders);
	}
}

void InjectorReviewDialog::applyFolderFilter(bool restoreSelection)
{
	if (m_galleryProxy) {
		m_galleryProxy->setFolderFilter(m_folderFilter, m_includeSubfolders);
	}
	if (restoreSelection) {
		restoreGallerySelection(m_selectedRelativePaths, true);
	}
	tmbiDiagTraceDialog(this, QStringLiteral("gallery.folder.filter"),
						QStringLiteral("folder=%1 sub=%2 visible=%3")
							.arg(m_folderFilter.isEmpty() ? QStringLiteral("(all)")
														 : m_folderFilter)
							.arg(m_includeSubfolders ? 1 : 0)
							.arg(m_galleryProxy ? m_galleryProxy->rowCount() : 0));
}

void InjectorReviewDialog::onFolderTreeSelectionChanged()
{
	if (m_shuttingDown || m_suppressFolderChange || !m_folderTree) {
		return;
	}
	const QList<QTreeWidgetItem*> selected = m_folderTree->selectedItems();
	QString folder;
	if (!selected.isEmpty() && selected.first()) {
		folder = selected.first()->data(0, Qt::UserRole).toString();
	}
	if (folder == m_folderFilter) {
		return;
	}
	if (!gateSelectionChange(
			QStringLiteral("Save or discard the current field edit before changing folders."))) {
		m_suppressFolderChange = true;
		if (m_folderFilter.isEmpty()) {
			if (m_folderTree->topLevelItemCount() > 0) {
				m_folderTree->setCurrentItem(m_folderTree->topLevelItem(0));
			}
		} else if (QTreeWidgetItem* item = findFolderItem(nullptr, m_folderFilter)) {
			m_folderTree->setCurrentItem(item);
		}
		m_suppressFolderChange = false;
		return;
	}
	m_folderFilter = folder;
	applyFolderFilter(true);
}

void InjectorReviewDialog::onIncludeSubfoldersToggled(bool checked)
{
	if (m_shuttingDown) {
		return;
	}
	if (checked == m_includeSubfolders) {
		return;
	}
	if (!gateSelectionChange(QStringLiteral(
			"Save or discard the current field edit before changing the folder filter."))) {
		if (m_includeSubfoldersCheck) {
			m_includeSubfoldersCheck->blockSignals(true);
			m_includeSubfoldersCheck->setChecked(m_includeSubfolders);
			m_includeSubfoldersCheck->blockSignals(false);
		}
		return;
	}
	m_includeSubfolders = checked;
	applyFolderFilter(true);
}

void InjectorReviewDialog::swapGalleryModel(const QVector<tmbi::AssetDraft>& assets)
{
	if (m_shuttingDown || !m_galleryProxy) {
		return;
	}

	// Sticky by asset identity across swaps (folder filter / draft refresh).
	const QStringList keepPaths = m_selectedRelativePaths.isEmpty()
									  && !m_selectedRelativePath.isEmpty()
									  ? QStringList{m_selectedRelativePath}
									  : m_selectedRelativePaths;

	auto* fresh = new InjectorAssetGalleryModel(this);
	fresh->setAttentionRules(m_attentionRules);
	fresh->setAssets(assets);

	InjectorAssetGalleryModel* old = m_galleryModel;
	m_galleryModel = fresh;
	m_galleryProxy->setSourceModel(fresh);

	bindGallerySelectionModel(m_tileView);
	bindGallerySelectionModel(m_listView);

	// Re-apply shared sort after model swap (proxy resets); sticky restore follows below.
	applyGallerySort(m_gallerySortColumn, m_gallerySortOrder, false);

	rebuildFolderTree(assets);

	if (dzApp) {
		dzApp->log(QStringLiteral("[TMBI Lifetime] gallery.model.swap | rows=%1 | dlg=%2")
					   .arg(fresh->rowCount())
					   .arg(quintptr(this), 0, 16),
				   QStringLiteral("TurboMetaBotInjector"));
	}

	if (old) {
		if (dzApp) {
			dzApp->log(QStringLiteral("[TMBI Lifetime] gallery.model.release | rows=%1 | dlg=%2")
						   .arg(old->rowCount())
						   .arg(quintptr(this), 0, 16),
					   QStringLiteral("TurboMetaBotInjector"));
		}
		delete old;
	}

	// Restore selection without firing discard/save prompts (sticky across folder filter).
	restoreGallerySelection(keepPaths);
}

int InjectorReviewDialog::getPluginApiRevision() const
{
	return TMBI_INJECTOR_API_REV;
}

int InjectorReviewDialog::productApiRevision()
{
	return TMBI_INJECTOR_API_REV;
}

bool InjectorReviewDialog::focusReviewDialogIfOpen()
{
	return InjectorInstanceRegistry::instance().focusFirstOpenDialog();
}

bool InjectorReviewDialog::launchReviewDialog()
{
	if (focusReviewDialogIfOpen()) {
		return true;
	}
	auto* dialog = new InjectorReviewDialog(nullptr);
	return dialog->openReviewDialog();
}

bool InjectorReviewDialog::openReviewDialog()
{
	if (m_shuttingDown) {
		return false;
	}
	if (focusReviewDialogIfOpen()) {
		shutdownReviewWindow();
		return true;
	}
	showReview();
	return true;
}

void InjectorReviewDialog::setDiagnosticTraceEnabled(bool enabled)
{
	tmbiDiagTraceSetEnabled(enabled);
}

bool InjectorReviewDialog::diagnosticTraceEnabled()
{
	return tmbiDiagTraceIsEnabled();
}

void InjectorReviewDialog::connectToApp()
{
	if (m_shuttingDown || !m_socket) {
		return;
	}
	if (m_socket->state() != QLocalSocket::UnconnectedState) {
		m_socket->abort();
	}

	m_handshakeOk = false;
	m_refreshButton->setEnabled(false);
	m_framing.reset();
	const QString pipe = QString::fromUtf8(tmbi::kPipeName);
	tmbiProductLog(QStringLiteral("ipc.connect.begin"),
				   QStringLiteral("pipe=%1 dlg=%2").arg(pipe).arg(quintptr(this), 0, 16));
	setStatus(QStringLiteral("Connecting to named pipe \"%1\"…").arg(pipe));
	m_socket->connectToServer(pipe);
}

void InjectorReviewDialog::onSocketConnected()
{
	if (m_shuttingDown) {
		return;
	}
	tmbiProductLog(QStringLiteral("ipc.connect.ok"));
	QJsonObject hello;
	hello.insert(QStringLiteral("op"), QString::fromUtf8(tmbi::kOpHello));
	hello.insert(QStringLiteral("protocol_version"), tmbi::kProtocolVersion);
	hello.insert(QStringLiteral("client"), QStringLiteral("injector_review_plugin"));

	const QByteArray payload = QJsonDocument(hello).toJson(QJsonDocument::Compact);
	if (!tmbi::Framing::writeMessage(m_socket, payload)) {
		tmbiProductLog(QStringLiteral("ipc.hello.write.fail"));
		setStatus(QStringLiteral("Connected, but failed to send hello."));
		return;
	}

	tmbiDiagTraceDialog(this, QStringLiteral("ipc.hello.sent"));
	setStatus(QStringLiteral("Connected — waiting for hello_ack…"));
}

void InjectorReviewDialog::onSocketDisconnected()
{
	if (m_shuttingDown) {
		return;
	}
	tmbiProductLog(QStringLiteral("ipc.disconnected"),
				   QStringLiteral("handshakeWas=%1 saveInFlight=%2 submitInFlight=%3 dirty=%4")
					   .arg(m_handshakeOk ? 1 : 0)
					   .arg(m_saveInFlight ? 1 : 0)
					   .arg(m_submitInFlight ? 1 : 0)
					   .arg(m_dirty ? 1 : 0));
	if (m_saveInFlight) {
		tmbiTelemetryLog(QStringLiteral("save.connection_lost"),
			QStringLiteral("session=%1 request=%2 batch=%3 attempt=%4")
				.arg(m_draft.sessionId(), m_pendingSaveRequestId,
					 m_pendingEditBatchId, m_pendingSaveAttemptId));
	}
	if (m_saveTimeoutTimer) {
		m_saveTimeoutTimer->stop();
	}
	m_handshakeOk = false;
	m_saveInFlight = false;
	m_submitInFlight = false;
	m_pendingSaveRequestId.clear();
	m_pendingEditBatchId.clear();
	m_pendingSaveAttemptId.clear();
	if (m_closeIntent != CloseIntent::None) {
		m_closeIntent = CloseIntent::None;
		setStatus(QStringLiteral("Disconnected during submit — window kept open."));
		return;
	}
	if (m_refreshButton) {
		m_refreshButton->setEnabled(false);
	}
	if (m_saveButton) {
		m_saveButton->setEnabled(false);
	}
	m_framing.reset();
	setStatus(QStringLiteral("Disconnected from Injector app."));
}

void InjectorReviewDialog::onSocketError()
{
	if (m_shuttingDown || !m_socket) {
		return;
	}
	tmbiProductLog(QStringLiteral("ipc.error"),
				   QStringLiteral("err=%1 state=%2")
					   .arg(m_socket->errorString())
					   .arg(static_cast<int>(m_socket->state())));
	setStatus(QStringLiteral("Pipe error: %1").arg(m_socket->errorString()));
}

void InjectorReviewDialog::requestListSessions()
{
	if (m_shuttingDown || !m_handshakeOk || !m_socket
		|| m_socket->state() != QLocalSocket::ConnectedState) {
		return;
	}
	if (!confirmDiscardIfDirty()) {
		return;
	}
	QJsonObject req;
	req.insert(QStringLiteral("op"), QString::fromUtf8(tmbi::kOpListSessions));
	tmbi::Framing::writeMessage(m_socket, QJsonDocument(req).toJson(QJsonDocument::Compact));
	setStatus(QStringLiteral("Requesting sessions…"));
}

void InjectorReviewDialog::requestFetchDraft(const QString& sessionId)
{
	if (m_shuttingDown || !m_socket) {
		return;
	}
	QJsonObject req;
	req.insert(QStringLiteral("op"), QString::fromUtf8(tmbi::kOpFetchDraft));
	req.insert(QStringLiteral("session_id"), sessionId);
	tmbi::Framing::writeMessage(m_socket, QJsonDocument(req).toJson(QJsonDocument::Compact));
	setStatus(QStringLiteral("Fetching draft %1…").arg(sessionId));
}

QStringList InjectorReviewDialog::sortedUnique(const QStringList& values)
{
	QStringList out = values;
	out.removeDuplicates();
	std::sort(out.begin(), out.end(), [](const QString& a, const QString& b) {
		return QString::localeAwareCompare(a, b) < 0;
	});
	return out;
}

QStringList InjectorReviewDialog::unionCategories(const QStringList& relativePaths) const
{
	QStringList out;
	for (const QString& path : relativePaths) {
		for (const tmbi::AssetDraft& asset : m_draft.assets()) {
			if (asset.relativePath == path) {
				out.append(asset.categories);
				break;
			}
		}
	}
	return sortedUnique(out);
}

QStringList InjectorReviewDialog::unionCompatibilities(const QStringList& relativePaths) const
{
	QStringList out;
	for (const QString& path : relativePaths) {
		for (const tmbi::AssetDraft& asset : m_draft.assets()) {
			if (asset.relativePath == path) {
				out.append(asset.compatibilities);
				break;
			}
		}
	}
	return sortedUnique(out);
}

bool InjectorReviewDialog::eventFilter(QObject* watched, QEvent* event)
{
	if (event->type() == QEvent::FocusIn && !m_loadingEditPanel && !m_shuttingDown
		&& !m_editLockPromptOpen) {
		if (watched == m_contentTypeEdit) {
			queueEditLock(EditLock::ContentType);
		}
	}
	return QDialog::eventFilter(watched, event);
}

void InjectorReviewDialog::queueEditLock(EditLock lock)
{
	if (m_shuttingDown || m_editLockPromptOpen || lock == EditLock::None) {
		return;
	}
	// Defer out of FocusIn/MousePress so a modal prompt cannot re-enter via focus restore.
	QTimer::singleShot(0, this, [this, lock]() {
		if (!m_shuttingDown && !m_editLockPromptOpen) {
			requestEditLock(lock);
		}
	});
}

void InjectorReviewDialog::focusLockedEditor()
{
	m_loadingEditPanel = true;
	if (m_editLock == EditLock::ContentType && m_contentTypeEdit) {
		m_contentTypeEdit->setFocus(Qt::OtherFocusReason);
	} else if (m_editLock == EditLock::Categories && m_categoriesEdit) {
		m_categoriesEdit->addLineEdit()->setFocus(Qt::OtherFocusReason);
	} else if (m_editLock == EditLock::Compatibilities && m_compatibilitiesEdit) {
		m_compatibilitiesEdit->addLineEdit()->setFocus(Qt::OtherFocusReason);
	}
	m_loadingEditPanel = false;
}

void InjectorReviewDialog::clearEditLock()
{
	m_editLock = EditLock::None;
	applyEditLockUi();
	updateModeChrome();
}

void InjectorReviewDialog::applyEditLockUi()
{
	const bool hasSel = !m_selectedRelativePaths.isEmpty();
	const bool lockNone = m_editLock == EditLock::None;
	// Non-locked fields must stay focusable so the operator can switch locks (TMBI-106).
	// Use read-only / non-interactive chrome — never setEnabled(false) for lock-out.
	if (m_contentTypeEdit) {
		m_contentTypeEdit->setEnabled(hasSel);
		m_contentTypeEdit->setReadOnly(hasSel && !lockNone
									   && m_editLock != EditLock::ContentType);
	}
	if (m_compatBaseEdit) {
		m_compatBaseEdit->setEnabled(hasSel);
		m_compatBaseEdit->setReadOnly(true);
	}
	if (m_contentTypeBrowseButton) {
		m_contentTypeBrowseButton->setEnabled(hasSel);
	}
	if (m_categoriesEdit) {
		m_categoriesEdit->setEnabled(hasSel);
		m_categoriesEdit->setInteractive(hasSel
										 && (lockNone || m_editLock == EditLock::Categories));
	}
	if (m_compatibilitiesEdit) {
		m_compatibilitiesEdit->setEnabled(hasSel);
		m_compatibilitiesEdit->setInteractive(
			hasSel && (lockNone || m_editLock == EditLock::Compatibilities));
	}
	updateFieldLockChrome();
	updateModeChrome();
}

void InjectorReviewDialog::updateFieldLockChrome()
{
	// Green ring around the whole locked field section (label + controls) as soon as
	// edit lock is taken (TMBI-114/115). Outline only; WA_StyledBackground + objectName
	// so QWidget borders actually paint (plain TagListEditor styling did not).
	const auto sectionChrome = [](QWidget* section, const QString& objectName, bool locked) {
		if (!section) {
			return;
		}
		section->setStyleSheet(
			locked
				? QStringLiteral(
					  "QWidget#%1 { border: 2px solid #22C55E; border-radius: 6px; "
					  "background-color: transparent; }")
					  .arg(objectName)
				: QStringLiteral(
					  "QWidget#%1 { border: 2px solid transparent; border-radius: 6px; "
					  "background-color: transparent; }")
					  .arg(objectName));
	};

	sectionChrome(m_contentTypeSection, QStringLiteral("tmbiContentTypeSection"),
				  m_editLock == EditLock::ContentType);
	sectionChrome(m_categoriesSection, QStringLiteral("tmbiCategoriesSection"),
				  m_editLock == EditLock::Categories);
	sectionChrome(m_compatibilitiesSection, QStringLiteral("tmbiCompatibilitiesSection"),
				  m_editLock == EditLock::Compatibilities);
}

void InjectorReviewDialog::updateModeChrome()
{
	// Yellow = active workspace (TMBI-111/113): select pane vs Input fields parent.
	// Moves as soon as a field holds the edit lock (same moment green appears on the
	// locked section) — not only after dirty. Green = which child section is locked.
	const bool editMode = m_editLock != EditLock::None;

	if (m_selectPane) {
		m_selectPane->setStyleSheet(
			editMode
				? QStringLiteral(
					  "QWidget#tmbiSelectPane { border: 3px solid transparent; border-radius: 6px; "
					  "background-color: transparent; }")
				: QStringLiteral(
					  "QWidget#tmbiSelectPane { border: 3px solid #FFD400; border-radius: 6px; "
					  "background-color: transparent; }"));
	}
	if (m_editBox) {
		// QGroupBox needs title padding so the ring does not clip the label.
		m_editBox->setStyleSheet(
			editMode
				? QStringLiteral(
					  "QGroupBox { border: 3px solid #FFD400; border-radius: 6px; "
					  "margin-top: 0.6em; background-color: transparent; }"
					  "QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px; }")
				: QStringLiteral(
					  "QGroupBox { border: 3px solid transparent; border-radius: 6px; "
					  "margin-top: 0.6em; background-color: transparent; }"
					  "QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px; }"));
	}
}

bool InjectorReviewDialog::requestEditLock(EditLock lock)
{
	if (m_shuttingDown || m_loadingEditPanel || m_editLockPromptOpen || lock == EditLock::None) {
		return false;
	}
	if (m_selectedRelativePaths.isEmpty()) {
		return false;
	}
	if (m_editLock == lock) {
		applyEditLockUi();
		return true;
	}
	if (m_dirty && m_editLock != EditLock::None) {
		m_editLockPromptOpen = true;
		const DirtyPromptResult result = promptDirtyEditAction(
			QStringLiteral("Switching fields discards or saves the current edit."));
		if (result == DirtyPromptResult::Cancel) {
			focusLockedEditor();
			// Hold the guard until after focus has settled so Qt's post-modal FocusIn
			// cannot reopen the same prompt (TMBI-107).
			QTimer::singleShot(0, this, [this]() {
				if (m_shuttingDown) {
					m_editLockPromptOpen = false;
					return;
				}
				focusLockedEditor();
				QTimer::singleShot(0, this, [this]() { m_editLockPromptOpen = false; });
			});
			return false;
		}
		if (result == DirtyPromptResult::SaveAndSwitch) {
			onSaveClicked();
			if (m_dirty) {
				m_editLockPromptOpen = false;
				focusLockedEditor();
				return false;
			}
		} else {
			// Discard: reload panel from selection without lock.
			setDirty(false);
			clearEditLock();
			syncEditPanelFromSelection(false);
		}
		m_editLockPromptOpen = false;
	}
	m_editLock = lock;
	if (lock == EditLock::ContentType && m_contentTypeEdit) {
		m_baselineContentType = m_contentTypeEdit->text();
	}
	applyEditLockUi();
	refreshDirtyState();
	return true;
}

InjectorReviewDialog::DirtyPromptResult
InjectorReviewDialog::promptDirtyEditAction(const QString& context)
{
	QMessageBox box(this);
	box.setWindowTitle(QStringLiteral("Unsaved edit"));
	box.setText(QStringLiteral("You have an unsaved field edit."));
	box.setInformativeText(context);
	auto* discardBtn = box.addButton(QStringLiteral("Discard Edit"), QMessageBox::DestructiveRole);
	auto* saveBtn = box.addButton(QStringLiteral("Save Edit"), QMessageBox::AcceptRole);
	box.addButton(QStringLiteral("Cancel"), QMessageBox::RejectRole);
	box.setDefaultButton(saveBtn);
	box.exec();
	if (box.clickedButton() == discardBtn) {
		return DirtyPromptResult::Discard;
	}
	if (box.clickedButton() == saveBtn) {
		return DirtyPromptResult::SaveAndSwitch;
	}
	return DirtyPromptResult::Cancel;
}

bool InjectorReviewDialog::isSelectionFrozenByEdit() const
{
	return m_dirty && m_editLock != EditLock::None;
}

bool InjectorReviewDialog::gateSelectionChange(const QString& context)
{
	if (m_shuttingDown) {
		return false;
	}
	if (!isSelectionFrozenByEdit()) {
		if (m_editLock != EditLock::None) {
			clearEditLock();
		}
		return true;
	}
	if (m_editLockPromptOpen) {
		return false;
	}

	m_editLockPromptOpen = true;
	const DirtyPromptResult result = promptDirtyEditAction(context);
	if (result == DirtyPromptResult::Cancel) {
		focusLockedEditor();
		QTimer::singleShot(0, this, [this]() {
			if (m_shuttingDown) {
				m_editLockPromptOpen = false;
				return;
			}
			focusLockedEditor();
			QTimer::singleShot(0, this, [this]() { m_editLockPromptOpen = false; });
		});
		return false;
	}
	if (result == DirtyPromptResult::SaveAndSwitch) {
		onSaveClicked();
		if (m_dirty || m_saveInFlight) {
			m_editLockPromptOpen = false;
			focusLockedEditor();
			return false;
		}
		clearEditLock();
	} else {
		setDirty(false);
		clearEditLock();
		if (!m_selectedRelativePaths.isEmpty()) {
			syncEditPanelFromSelection(false);
		}
	}
	m_editLockPromptOpen = false;
	return true;
}

void InjectorReviewDialog::clearEditPanel()
{
	m_loadingEditPanel = true;
	m_selectedRelativePath.clear();
	m_baselineContentType.clear();
	m_editLock = EditLock::None;
	if (m_pathLabel) {
		m_pathLabel->setText(QStringLiteral("(no asset selected)"));
	}
	if (m_confidenceLabel) {
		m_confidenceLabel->clear();
	}
	if (m_contentTypeEdit) {
		m_contentTypeEdit->clear();
		m_contentTypeEdit->setPlaceholderText(QString());
	}
	if (m_categoriesEdit) {
		m_categoriesEdit->clearAll();
	}
	if (m_compatibilitiesEdit) {
		m_compatibilitiesEdit->clearAll();
	}
	if (m_compatBaseEdit) {
		m_compatBaseEdit->clear();
		m_compatBaseEdit->setPlaceholderText(QString());
	}
	if (m_provenanceLabel) {
		m_provenanceLabel->clear();
	}
	if (m_conflictsLabel) {
		m_conflictsLabel->clear();
	}
	m_loadingEditPanel = false;
	setDirty(false);
	applyEditLockUi();
}

void InjectorReviewDialog::fillScalarFieldsFromSelection(const QStringList& relativePaths,
														 bool keepLockedField)
{
	QStringList contentTypes;
	QStringList compatBases;
	QVector<bool> explicitNoneValues;
	for (const QString& path : relativePaths) {
		for (const tmbi::AssetDraft& asset : m_draft.assets()) {
			if (asset.relativePath == path) {
				contentTypes.append(asset.contentType);
				compatBases.append(asset.compatibilityBase);
				explicitNoneValues.append(asset.compatibilityExplicitNone);
				break;
			}
		}
	}
	const bool ctUnanimous = !contentTypes.isEmpty()
		&& std::all_of(contentTypes.begin(), contentTypes.end(),
					   [&](const QString& v) { return v == contentTypes.first(); });
	const bool baseUnanimous = !compatBases.isEmpty()
		&& std::all_of(compatBases.begin(), compatBases.end(),
					   [&](const QString& v) { return v == compatBases.first(); });
	const bool noneUnanimous = !explicitNoneValues.isEmpty()
		&& std::all_of(explicitNoneValues.begin(), explicitNoneValues.end(),
					   [&](bool v) { return v == explicitNoneValues.first(); });

	if (!(keepLockedField && m_editLock == EditLock::ContentType) && m_contentTypeEdit) {
		m_contentTypeEdit->setPlaceholderText(
			ctUnanimous ? QString()
						: QStringLiteral("Mixed values — edit to set all selected"));
		m_contentTypeEdit->setText(ctUnanimous ? contentTypes.first() : QString());
		m_baselineContentType = m_contentTypeEdit->text();
	}
	if (m_compatBaseEdit) {
		const bool explicitNone = noneUnanimous && explicitNoneValues.first();
		if (baseUnanimous && !compatBases.first().isEmpty()) {
			m_compatBaseEdit->setPlaceholderText(QString());
			m_compatBaseEdit->setText(compatBases.first());
		} else if (explicitNone) {
			m_compatBaseEdit->setPlaceholderText(QString());
			m_compatBaseEdit->setText(QStringLiteral("No compatibility"));
		} else {
			m_compatBaseEdit->clear();
			m_compatBaseEdit->setPlaceholderText(
				baseUnanimous ? QStringLiteral("No CompatibilityBase")
							  : QStringLiteral("Mixed values"));
		}
	}
}

void InjectorReviewDialog::fillTagEditorsFromSelection(const QStringList& relativePaths,
													   bool keepLockedField)
{
	const bool keepCats = keepLockedField && m_editLock == EditLock::Categories;
	const bool keepComps = keepLockedField && m_editLock == EditLock::Compatibilities;
	if (m_categoriesEdit) {
		m_categoriesEdit->setBaseTags(unionCategories(relativePaths), keepCats);
	}
	if (m_compatibilitiesEdit) {
		m_compatibilitiesEdit->setBaseTags(unionCompatibilities(relativePaths), keepComps);
	}
}

void InjectorReviewDialog::syncEditPanelFromSelection(bool keepLockedField)
{
	m_loadingEditPanel = true;
	const QStringList& paths = m_selectedRelativePaths;
	if (paths.isEmpty()) {
		m_loadingEditPanel = false;
		clearEditPanel();
		return;
	}

	if (paths.size() == 1) {
		m_selectedRelativePath = paths.first();
		const tmbi::AssetDraft* asset = nullptr;
		for (const tmbi::AssetDraft& a : m_draft.assets()) {
			if (a.relativePath == m_selectedRelativePath) {
				asset = &a;
				break;
			}
		}
		if (m_pathLabel) {
			m_pathLabel->setText(m_selectedRelativePath);
		}
		if (asset) {
			if (m_confidenceLabel) {
				m_confidenceLabel->setText(tmbi::confidenceLabel(asset->confidence).isEmpty()
											   ? QStringLiteral("—")
											   : tmbi::confidenceLabel(asset->confidence));
			}
			if (m_provenanceLabel) {
				m_provenanceLabel->setText(
					asset->provenance.isEmpty() ? QStringLiteral("—")
												: asset->provenance.join(QStringLiteral(", ")));
			}
			if (m_conflictsLabel) {
				m_conflictsLabel->setText(
					asset->conflicts.isEmpty() ? QStringLiteral("—")
											   : asset->conflicts.join(QStringLiteral("; ")));
			}
		}
	} else {
		m_selectedRelativePath.clear();
		if (m_pathLabel) {
			m_pathLabel->setText(QStringLiteral("%1 assets selected").arg(paths.size()));
		}
		if (m_confidenceLabel) {
			m_confidenceLabel->setText(QStringLiteral("—"));
		}
		if (m_provenanceLabel) {
			m_provenanceLabel->setText(
				QStringLiteral("Select assets first, then edit. Selection is frozen until Save or Discard."));
		}
		if (m_conflictsLabel) {
			m_conflictsLabel->clear();
		}
	}

	fillScalarFieldsFromSelection(paths, keepLockedField);
	fillTagEditorsFromSelection(paths, keepLockedField);
	if (!keepLockedField) {
		m_editLock = EditLock::None;
		setDirty(false);
	}
	m_loadingEditPanel = false;
	applyEditLockUi();
	refreshDirtyState();
}

tmbi::AssetDraft* InjectorReviewDialog::assetByPath(const QString& relativePath)
{
	if (relativePath.isEmpty()) {
		return nullptr;
	}
	for (tmbi::AssetDraft& asset : m_draft.assets()) {
		if (asset.relativePath == relativePath) {
			return &asset;
		}
	}
	return nullptr;
}

tmbi::AssetDraft* InjectorReviewDialog::selectedAsset()
{
	return assetByPath(m_selectedRelativePath);
}

const tmbi::AssetDraft* InjectorReviewDialog::selectedAsset() const
{
	if (m_selectedRelativePath.isEmpty()) {
		return nullptr;
	}
	for (const tmbi::AssetDraft& asset : m_draft.assets()) {
		if (asset.relativePath == m_selectedRelativePath) {
			return &asset;
		}
	}
	return nullptr;
}

void InjectorReviewDialog::applyDirtyPatchToLocalDraft(const QStringList& relativePaths,
													   const DirtyFieldPatch& patch)
{
	if (patch.isEmpty()) {
		return;
	}
	for (const QString& path : relativePaths) {
		tmbi::AssetDraft* asset = assetByPath(path);
		if (!asset) {
			continue;
		}
		if (patch.hasContentType) {
			asset->contentType = patch.contentType;
		}
		if (!patch.categoriesAdd.isEmpty() || !patch.categoriesRemove.isEmpty()) {
			for (const QString& r : patch.categoriesRemove) {
				asset->categories.removeAll(r);
			}
			for (const QString& a : patch.categoriesAdd) {
				if (!asset->categories.contains(a)) {
					asset->categories.append(a);
				}
			}
		}
		if (!patch.compatibilitiesAdd.isEmpty() || !patch.compatibilitiesRemove.isEmpty()) {
			for (const QString& r : patch.compatibilitiesRemove) {
				asset->compatibilities.removeAll(r);
			}
			for (const QString& a : patch.compatibilitiesAdd) {
				if (!asset->compatibilities.contains(a)) {
					asset->compatibilities.append(a);
				}
			}
		}
		if (m_galleryModel) {
			m_galleryModel->updateAsset(*asset);
		}
	}
}

bool InjectorReviewDialog::buildDirtyPatch(DirtyFieldPatch* outPatch) const
{
	if (!outPatch) {
		return false;
	}
	DirtyFieldPatch patch;
	if (m_editLock == EditLock::ContentType && m_contentTypeEdit
		&& m_contentTypeEdit->text() != m_baselineContentType) {
		patch.hasContentType = true;
		patch.contentType = m_contentTypeEdit->text().trimmed();
	} else if (m_editLock == EditLock::Categories && m_categoriesEdit
			   && m_categoriesEdit->hasPending()) {
		patch.categoriesAdd = m_categoriesEdit->pendingAdds();
		patch.categoriesRemove = m_categoriesEdit->pendingRemoves();
	} else if (m_editLock == EditLock::Compatibilities && m_compatibilitiesEdit
			   && m_compatibilitiesEdit->hasPending()) {
		patch.compatibilitiesAdd = m_compatibilitiesEdit->pendingAdds();
		patch.compatibilitiesRemove = m_compatibilitiesEdit->pendingRemoves();
	}
	*outPatch = patch;
	return !patch.isEmpty();
}

void InjectorReviewDialog::refreshDirtyState()
{
	DirtyFieldPatch patch;
	const bool patchDirty = buildDirtyPatch(&patch);
	const bool composing =
		(m_editLock == EditLock::Categories && m_categoriesEdit && m_categoriesEdit->isComposing())
		|| (m_editLock == EditLock::Compatibilities && m_compatibilitiesEdit
			&& m_compatibilitiesEdit->isComposing());
	setDirty(patchDirty || composing);
}

void InjectorReviewDialog::setDirty(bool dirty)
{
	const bool wasDirty = m_dirty;
	m_dirty = dirty;
	if (wasDirty != dirty) {
		QStringList assetIds;
		for (const QString& path : m_selectedRelativePaths) {
			assetIds.append(tmbi::telemetryStableId(QStringLiteral("asset"), path));
		}
		tmbiTelemetryLog(QStringLiteral("edit.dirty_state"),
			QStringLiteral("session=%1 field=%2 dirty=%3 assets=%4 asset_ids=%5")
				.arg(m_draft.sessionId())
				.arg(static_cast<int>(m_editLock))
				.arg(dirty ? 1 : 0)
				.arg(assetIds.size())
				.arg(assetIds.join(QLatin1Char(','))));
	}
	if (m_saveButton) {
		m_saveButton->setEnabled(dirty && m_handshakeOk && !m_selectedRelativePaths.isEmpty()
								 && !m_saveInFlight);
	}
	updateModeChrome();
}

bool InjectorReviewDialog::confirmDiscardIfDirty()
{
	if (!m_dirty) {
		return true;
	}
	const DirtyPromptResult result = promptDirtyEditAction(
		QStringLiteral("Continue only after discarding or saving the current field edit."));
	if (result == DirtyPromptResult::Cancel) {
		return false;
	}
	if (result == DirtyPromptResult::SaveAndSwitch) {
		onSaveClicked();
		return !m_dirty;
	}
	setDirty(false);
	clearEditLock();
	syncEditPanelFromSelection(false);
	return true;
}

QStringList InjectorReviewDialog::selectedGalleryPaths() const
{
	QStringList paths;
	QAbstractItemView* view = activeGalleryView();
	if (!view || !view->selectionModel() || !m_galleryProxy) {
		return paths;
	}
	const QModelIndexList indexes = view->selectionModel()->selectedRows(
		InjectorAssetGalleryModel::NameColumn);
	const QModelIndexList useIndexes =
		indexes.isEmpty() ? view->selectionModel()->selectedIndexes() : indexes;
	paths.reserve(useIndexes.size());
	for (const QModelIndex& index : useIndexes) {
		if (!index.isValid()) {
			continue;
		}
		const QString path =
			index.data(InjectorAssetGalleryModel::RelativePathRole).toString();
		if (!path.isEmpty()) {
			paths.append(path);
		}
	}
	paths.removeDuplicates();
	return paths;
}

bool InjectorReviewDialog::restoreGallerySelection(const QStringList& relativePaths,
												   bool syncEditPanel)
{
	QAbstractItemView* view = activeGalleryView();
	if (!m_galleryModel || !m_galleryProxy || !view || !view->selectionModel()) {
		m_selectedRelativePaths.clear();
		m_selectedRelativePath.clear();
		if (m_selectionCountLabel) {
			m_selectionCountLabel->setText(QStringLiteral("0 selected"));
		}
		if (syncEditPanel) {
			clearEditPanel();
		}
		return false;
	}

	// TMBI-98: Invert/Select All must not jump the viewport to the top.
	const bool hadAutoScroll = view->hasAutoScroll();
	view->setAutoScroll(false);
	const int scrollY = view->verticalScrollBar() ? view->verticalScrollBar()->value() : 0;

	m_suppressSelectionChange = true;
	QItemSelection selection;
	QModelIndex first;
	QModelIndex preferCurrent;
	const QString preferPath = m_selectedRelativePath.isEmpty()
								   ? (relativePaths.isEmpty() ? QString() : relativePaths.first())
								   : m_selectedRelativePath;

	for (int row = 0; row < m_galleryProxy->rowCount(); ++row) {
		const QModelIndex idx = m_galleryProxy->index(row, InjectorAssetGalleryModel::NameColumn);
		const QString path =
			idx.data(InjectorAssetGalleryModel::RelativePathRole).toString();
		if (path.isEmpty() || !relativePaths.contains(path)) {
			continue;
		}
		const QModelIndex right =
			m_galleryProxy->index(row, InjectorAssetGalleryModel::ColumnCount - 1);
		selection.select(idx, right);
		if (!first.isValid()) {
			first = idx;
		}
		if (!preferPath.isEmpty() && path == preferPath) {
			preferCurrent = idx;
		}
	}
	QItemSelectionModel* sm = view->selectionModel();
	sm->select(selection, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
	const QModelIndex current = preferCurrent.isValid() ? preferCurrent : first;
	sm->setCurrentIndex(current.isValid() ? current : QModelIndex(),
						QItemSelectionModel::NoUpdate);
	m_suppressSelectionChange = false;

	if (view->verticalScrollBar()) {
		view->verticalScrollBar()->setValue(scrollY);
	}
	view->setAutoScroll(hadAutoScroll);

	const bool keepLock = false; // TMBI-110: never keep a dirty lock across selection restore
	m_selectedRelativePaths = selectedGalleryPaths();
	if (m_selectionCountLabel) {
		m_selectionCountLabel->setText(
			QStringLiteral("%1 selected").arg(m_selectedRelativePaths.size()));
	}

	if (!syncEditPanel) {
		return !m_selectedRelativePaths.isEmpty();
	}

	if (m_selectedRelativePaths.isEmpty()) {
		clearEditPanel();
		return false;
	}
	syncEditPanelFromSelection(keepLock);
	return true;
}

bool InjectorReviewDialog::selectGalleryPath(const QString& relativePath)
{
	if (relativePath.isEmpty()) {
		return restoreGallerySelection({});
	}
	return restoreGallerySelection(QStringList{relativePath});
}

void InjectorReviewDialog::onSelectAllVisible()
{
	QAbstractItemView* view = activeGalleryView();
	if (m_shuttingDown || !m_galleryProxy || !view || !view->selectionModel()) {
		return;
	}
	if (!gateSelectionChange(QStringLiteral(
			"Save or discard the current field edit before changing the selection."))) {
		restoreGallerySelection(m_selectedRelativePaths, false);
		return;
	}
	QStringList all;
	all.reserve(m_galleryProxy->rowCount());
	for (int row = 0; row < m_galleryProxy->rowCount(); ++row) {
		const QModelIndex idx = m_galleryProxy->index(row, InjectorAssetGalleryModel::NameColumn);
		const QString path = idx.data(InjectorAssetGalleryModel::RelativePathRole).toString();
		if (!path.isEmpty()) {
			all.append(path);
		}
	}
	restoreGallerySelection(all);
	tmbiDiagTraceDialog(this, QStringLiteral("gallery.select.all"),
						QStringLiteral("count=%1").arg(all.size()));
}

void InjectorReviewDialog::onSelectNoneVisible()
{
	if (m_shuttingDown || !activeGalleryView() || !activeGalleryView()->selectionModel()) {
		return;
	}
	if (!gateSelectionChange(QStringLiteral(
			"Save or discard the current field edit before clearing the selection."))) {
		restoreGallerySelection(m_selectedRelativePaths, false);
		return;
	}
	restoreGallerySelection({});
	tmbiDiagTraceDialog(this, QStringLiteral("gallery.select.none"));
}

void InjectorReviewDialog::onInvertVisibleSelection()
{
	QAbstractItemView* view = activeGalleryView();
	if (m_shuttingDown || !m_galleryProxy || !view || !view->selectionModel()) {
		return;
	}
	if (!gateSelectionChange(QStringLiteral(
			"Save or discard the current field edit before changing the selection."))) {
		restoreGallerySelection(m_selectedRelativePaths, false);
		return;
	}
	const QSet<QString> currently(m_selectedRelativePaths.begin(), m_selectedRelativePaths.end());
	QStringList inverted;
	inverted.reserve(m_galleryProxy->rowCount());
	for (int row = 0; row < m_galleryProxy->rowCount(); ++row) {
		const QModelIndex idx = m_galleryProxy->index(row, InjectorAssetGalleryModel::NameColumn);
		const QString path = idx.data(InjectorAssetGalleryModel::RelativePathRole).toString();
		if (path.isEmpty()) {
			continue;
		}
		if (!currently.contains(path)) {
			inverted.append(path);
		}
	}
	restoreGallerySelection(inverted);
	tmbiDiagTraceDialog(this, QStringLiteral("gallery.select.invert"),
						QStringLiteral("count=%1").arg(inverted.size()));
}

void InjectorReviewDialog::onGallerySelectionChanged()
{
	if (m_shuttingDown || m_loadingEditPanel || m_suppressSelectionChange) {
		return;
	}

	const QStringList paths = selectedGalleryPaths();
	const QSet<QString> pathSet(paths.begin(), paths.end());
	const QSet<QString> prevSet(m_selectedRelativePaths.begin(), m_selectedRelativePaths.end());
	if (pathSet == prevSet) {
		if (m_selectionCountLabel) {
			m_selectionCountLabel->setText(QStringLiteral("%1 selected").arg(paths.size()));
		}
		return;
	}

	// TMBI-110: frozen selection while dirty field lock — gate before accepting a new set.
	if (!gateSelectionChange(QStringLiteral(
			"Save or discard the current field edit before changing which assets are selected."))) {
		restoreGallerySelection(m_selectedRelativePaths, false);
		return;
	}

	m_selectedRelativePaths = paths;
	if (m_selectionCountLabel) {
		m_selectionCountLabel->setText(QStringLiteral("%1 selected").arg(paths.size()));
	}
	if (paths.isEmpty()) {
		clearEditPanel();
		return;
	}
	syncEditPanelFromSelection(false);
}

void InjectorReviewDialog::onScalarEdited()
{
	if (m_shuttingDown || m_loadingEditPanel || m_selectedRelativePaths.isEmpty()) {
		return;
	}
	refreshDirtyState();
}

void InjectorReviewDialog::onTagPendingChanged()
{
	if (m_shuttingDown || m_loadingEditPanel || m_selectedRelativePaths.isEmpty()) {
		return;
	}
	// Add/✕ can land before deferred FocusIn lock — take the lock sync when activity appears.
	if (m_editLock == EditLock::None) {
		if (m_categoriesEdit && m_categoriesEdit->hasEditActivity()) {
			requestEditLock(EditLock::Categories);
		} else if (m_compatibilitiesEdit && m_compatibilitiesEdit->hasEditActivity()) {
			requestEditLock(EditLock::Compatibilities);
		}
	}
	refreshDirtyState();
}

void InjectorReviewDialog::ensureCategoryCompletionPaths()
{
	if (!m_categoriesEdit) {
		return;
	}
	if (!InjectorCategoryPaths::hasCachedDefaultCategoryPaths()) {
		InjectorCategoryPaths::defaultCategoryPaths();
	}
	m_categoriesEdit->setCompletionPaths(InjectorCategoryPaths::cachedDefaultCategoryPaths());
}

void InjectorReviewDialog::refreshPathCompleters()
{
	if (m_contentTypeCompletionModel) {
		m_contentTypeCompletionModel->setStringList(InjectorContentTypePaths::contentTypePaths());
	}
	if (m_categoriesEdit) {
		m_categoriesEdit->setCompletionPaths(InjectorCategoryPaths::defaultCategoryPaths());
	}
	syncSessionMintedCompatBases();
	const QStringList compatPaths = InjectorCompatibilityPaths::compatibilityPaths();
	if (m_compatibilitiesEdit) {
		m_compatibilitiesEdit->setCompletionPaths(compatPaths);
	}
}

void InjectorReviewDialog::onCategoriesBrowseRequested()
{
	if (m_shuttingDown || m_loadingEditPanel || m_selectedRelativePaths.isEmpty()
		|| !m_categoriesEdit) {
		return;
	}
	if (!requestEditLock(EditLock::Categories)) {
		return;
	}

	InjectorCategoryTreeDialog dlg(this);
	tmbiDiagTraceDialog(
		this, QStringLiteral("categories.browse.open"),
		QStringLiteral("paths=%1 cached=%2")
			.arg(InjectorCategoryPaths::cachedDefaultCategoryPaths().size())
			.arg(InjectorCategoryPaths::hasCachedDefaultCategoryPaths() ? 1 : 0));
	if (dlg.exec() != QDialog::Accepted) {
		tmbiDiagTraceDialog(this, QStringLiteral("categories.browse.cancel"));
		ensureCategoryCompletionPaths();
		return;
	}
	const QString path = dlg.selectedPath();
	ensureCategoryCompletionPaths();
	if (path.isEmpty()) {
		return;
	}
	tmbiProductLog(QStringLiteral("categories.browse.pick"), path);
	m_categoriesEdit->addTag(path);
	refreshDirtyState();
}

void InjectorReviewDialog::syncSessionMintedCompatBases()
{
	QStringList mints;
	for (const tmbi::AssetDraft& asset : m_draft.assets()) {
		if (!asset.compatibilityBase.trimmed().isEmpty()) {
			mints.append(asset.compatibilityBase);
		}
	}
	InjectorCompatibilityPaths::setSessionMintedBases(sortedUnique(mints));
}

void InjectorReviewDialog::onCompatibilitiesBrowseRequested()
{
	if (m_shuttingDown || m_loadingEditPanel || m_selectedRelativePaths.isEmpty()
		|| !m_compatibilitiesEdit) {
		return;
	}
	if (!requestEditLock(EditLock::Compatibilities)) {
		return;
	}

	syncSessionMintedCompatBases();
	InjectorCompatibilityTreeDialog dlg(this);
	tmbiDiagTraceDialog(
		this, QStringLiteral("compat.browse.open"),
		QStringLiteral("paths=%1 cached=%2 source=%3")
			.arg(InjectorCompatibilityPaths::cachedPaths().size())
			.arg(InjectorCompatibilityPaths::hasCachedPaths() ? 1 : 0)
			.arg(static_cast<int>(InjectorCompatibilityPaths::cachedSource())));
	if (dlg.exec() != QDialog::Accepted) {
		tmbiDiagTraceDialog(this, QStringLiteral("compat.browse.cancel"));
		refreshPathCompleters();
		return;
	}
	const QString path = dlg.selectedPath();
	refreshPathCompleters();
	if (path.isEmpty()) {
		return;
	}
	tmbiProductLog(QStringLiteral("compat.browse.pick"), path);
	m_compatibilitiesEdit->addTag(path);
	refreshDirtyState();
}

void InjectorReviewDialog::onContentTypeBrowseRequested()
{
	if (m_shuttingDown || m_loadingEditPanel || m_selectedRelativePaths.isEmpty()
		|| !m_contentTypeEdit) {
		return;
	}
	if (!requestEditLock(EditLock::ContentType)) {
		return;
	}

	const QStringList paths = InjectorContentTypePaths::contentTypePaths();
	InjectorPathBrowseDialog dlg(QStringLiteral("Browse ContentType"), this);
	dlg.setPaths(paths);
	tmbiDiagTraceDialog(this, QStringLiteral("contenttype.browse.open"),
						QStringLiteral("paths=%1").arg(paths.size()));
	if (dlg.exec() != QDialog::Accepted) {
		tmbiDiagTraceDialog(this, QStringLiteral("contenttype.browse.cancel"));
		return;
	}
	const QString path = dlg.selectedPath();
	if (path.isEmpty()) {
		return;
	}
	tmbiProductLog(QStringLiteral("contenttype.browse.pick"), path);
	m_contentTypeEdit->setText(path);
	onScalarEdited();
}

void InjectorReviewDialog::onSaveClicked()
{
	if (m_shuttingDown || !m_handshakeOk || !m_socket
		|| m_socket->state() != QLocalSocket::ConnectedState) {
		tmbiProductLog(QStringLiteral("ipc.save.skip"),
					   QStringLiteral("handshake=%1 state=%2")
						   .arg(m_handshakeOk ? 1 : 0)
						   .arg(m_socket ? static_cast<int>(m_socket->state()) : -1));
		return;
	}
	if (!m_dirty || m_saveInFlight || m_selectedRelativePaths.isEmpty()) {
		tmbiProductLog(QStringLiteral("ipc.save.skip"),
					   QStringLiteral("paths=%1 dirty=%2 inFlight=%3")
						   .arg(m_selectedRelativePaths.size())
						   .arg(m_dirty ? 1 : 0)
						   .arg(m_saveInFlight ? 1 : 0));
		return;
	}

	// Commit typed-but-not-Add category/compat text into pending before building the patch.
	if (m_editLock == EditLock::Categories && m_categoriesEdit && m_categoriesEdit->isComposing()) {
		m_categoriesEdit->commitCompose();
	} else if (m_editLock == EditLock::Compatibilities && m_compatibilitiesEdit
			   && m_compatibilitiesEdit->isComposing()) {
		m_compatibilitiesEdit->commitCompose();
	}

	DirtyFieldPatch patch;
	if (!buildDirtyPatch(&patch)) {
		tmbiProductLog(QStringLiteral("ipc.save.skip"), QStringLiteral("empty dirty patch"));
		clearEditLock();
		setDirty(false);
		return;
	}
	QString categoryError;
	if (!tmbi::validateCategoryPaths(patch.categoriesAdd, &categoryError)) {
		QMessageBox::warning(this, QStringLiteral("Invalid category"),
			categoryError + QStringLiteral("\n\nCategories must use a nested /Default/... path."));
		setStatus(categoryError);
		return;
	}
	if (patch.hasContentType && !patch.contentType.trimmed().isEmpty()) {
		const QString value = patch.contentType.trimmed();
		const QStringList known = InjectorContentTypePaths::contentTypePaths();
		if (!known.contains(value, Qt::CaseInsensitive)
			&& QMessageBox::question(this, QStringLiteral("Remember ContentType?"),
					QStringLiteral("Add '%1' to future ContentType suggestions?").arg(value))
				== QMessageBox::Yes) {
			InjectorContentTypePaths::addUserContentTypePath(value);
			refreshPathCompleters();
		}
	}
	for (const QString& value : patch.categoriesAdd) {
		const QStringList known = InjectorCategoryPaths::defaultCategoryPaths();
		if (!known.contains(value, Qt::CaseInsensitive)
			&& QMessageBox::question(this, QStringLiteral("Remember category?"),
					QStringLiteral("Add '%1' to future category suggestions?").arg(value))
				== QMessageBox::Yes) {
			InjectorCategoryPaths::addUserCategoryPath(value);
			ensureCategoryCompletionPaths();
		}
	}

	m_pendingSaveRequestId = tmbi::telemetryCorrelationId(QStringLiteral("req"));
	m_pendingEditBatchId = tmbi::telemetryCorrelationId(QStringLiteral("batch"));
	m_pendingSaveAttemptId = tmbi::telemetryCorrelationId(QStringLiteral("save"));
	QString fieldName = QStringLiteral("unknown");
	QStringList valueSummaries;
	switch (m_editLock) {
	case EditLock::ContentType:
		fieldName = QStringLiteral("content_type");
		valueSummaries.append(QStringLiteral("old={%1} new={%2}")
			.arg(tmbi::telemetrySafeSummary(m_baselineContentType),
				 tmbi::telemetrySafeSummary(patch.contentType)));
		break;
	case EditLock::Categories:
		fieldName = QStringLiteral("categories");
		valueSummaries.append(QStringLiteral("old={%1} add={%2} remove={%3}")
			.arg(tmbi::telemetrySafeSummary(unionCategories(m_selectedRelativePaths).join(QLatin1Char('\n'))),
				 tmbi::telemetrySafeSummary(patch.categoriesAdd.join(QLatin1Char('\n'))),
				 tmbi::telemetrySafeSummary(patch.categoriesRemove.join(QLatin1Char('\n')))));
		break;
	case EditLock::Compatibilities:
		fieldName = QStringLiteral("compatibilities");
		valueSummaries.append(QStringLiteral("old={%1} add={%2} remove={%3}")
			.arg(tmbi::telemetrySafeSummary(unionCompatibilities(m_selectedRelativePaths).join(QLatin1Char('\n'))),
				 tmbi::telemetrySafeSummary(patch.compatibilitiesAdd.join(QLatin1Char('\n'))),
				 tmbi::telemetrySafeSummary(patch.compatibilitiesRemove.join(QLatin1Char('\n')))));
		break;
	case EditLock::None:
		break;
	}
	QStringList assetIds;
	for (const QString& path : m_selectedRelativePaths) {
		assetIds.append(tmbi::telemetryStableId(QStringLiteral("asset"), path));
	}
	const QString telemetryContext =
		QStringLiteral("session=%1 request=%2 batch=%3 attempt=%4 field=%5 assets=%6 asset_ids=%7 value={%8}")
			.arg(m_draft.sessionId(), m_pendingSaveRequestId, m_pendingEditBatchId,
				 m_pendingSaveAttemptId, fieldName)
			.arg(m_selectedRelativePaths.size())
			.arg(assetIds.join(QLatin1Char(',')), valueSummaries.join(QLatin1Char(' ')));
	tmbiTelemetryLog(QStringLiteral("save.activated"), telemetryContext);

	applyDirtyPatchToLocalDraft(m_selectedRelativePaths, patch);
	tmbiTelemetryLog(QStringLiteral("edit.local_draft_mutated"), telemetryContext);
	// Keep the union display in sync with the patched draft immediately (TMBI-109).
	if (!patch.categoriesAdd.isEmpty() || !patch.categoriesRemove.isEmpty()
		|| !patch.compatibilitiesAdd.isEmpty() || !patch.compatibilitiesRemove.isEmpty()) {
		fillTagEditorsFromSelection(m_selectedRelativePaths, false);
	}

	QJsonObject patchObj;
	if (patch.hasContentType) {
		patchObj.insert(QStringLiteral("content_type"), patch.contentType);
	}
	if (!patch.categoriesAdd.isEmpty()) {
		QJsonArray arr;
		for (const QString& c : patch.categoriesAdd) {
			arr.append(c);
		}
		patchObj.insert(QStringLiteral("categories_add"), arr);
	}
	if (!patch.categoriesRemove.isEmpty()) {
		QJsonArray arr;
		for (const QString& c : patch.categoriesRemove) {
			arr.append(c);
		}
		patchObj.insert(QStringLiteral("categories_remove"), arr);
	}
	if (!patch.compatibilitiesAdd.isEmpty()) {
		QJsonArray arr;
		for (const QString& c : patch.compatibilitiesAdd) {
			arr.append(c);
		}
		patchObj.insert(QStringLiteral("compatibilities_add"), arr);
	}
	if (!patch.compatibilitiesRemove.isEmpty()) {
		QJsonArray arr;
		for (const QString& c : patch.compatibilitiesRemove) {
			arr.append(c);
		}
		patchObj.insert(QStringLiteral("compatibilities_remove"), arr);
	}

	QJsonArray pathsArr;
	for (const QString& path : m_selectedRelativePaths) {
		pathsArr.append(path);
	}

	QJsonObject req;
	req.insert(QStringLiteral("op"), QString::fromUtf8(tmbi::kOpSaveEdits));
	req.insert(QStringLiteral("session_id"), m_draft.sessionId());
	req.insert(QStringLiteral("base_revision"), m_draft.revision());
	req.insert(QStringLiteral("paths"), pathsArr);
	req.insert(QStringLiteral("patch"), patchObj);
	req.insert(QStringLiteral("request_id"), m_pendingSaveRequestId);
	req.insert(QStringLiteral("edit_batch_id"), m_pendingEditBatchId);
	req.insert(QStringLiteral("save_attempt_id"), m_pendingSaveAttemptId);

	m_saveInFlight = true;
	// Return to select mode immediately on Save (TMBI-111): unlock fields, yellow ring
	// back on folder+gallery. If IPC fails, restore the lock below.
	m_lockToRestoreAfterFailedSave = m_editLock;
	clearEditLock();
	setDirty(false);
	updateModeChrome();
	tmbiProductLog(QStringLiteral("ipc.save.begin"),
				   QStringLiteral("session=%1 base_rev=%2 paths=%3 lock=%4")
					   .arg(m_draft.sessionId())
					   .arg(m_draft.revision())
					   .arg(m_selectedRelativePaths.size())
					   .arg(static_cast<int>(m_lockToRestoreAfterFailedSave)));
	if (!tmbi::Framing::writeMessage(m_socket, QJsonDocument(req).toJson(QJsonDocument::Compact))) {
		m_saveInFlight = false;
		if (m_lockToRestoreAfterFailedSave != EditLock::None) {
			m_editLock = m_lockToRestoreAfterFailedSave;
			m_lockToRestoreAfterFailedSave = EditLock::None;
			applyEditLockUi();
		}
		setDirty(true);
		updateModeChrome();
		tmbiProductLog(QStringLiteral("ipc.save.write.fail"));
		tmbiTelemetryLog(QStringLiteral("save.ipc_write_failed"), telemetryContext);
		m_pendingSaveRequestId.clear();
		m_pendingEditBatchId.clear();
		m_pendingSaveAttemptId.clear();
		setStatus(QStringLiteral("Save failed: could not write to pipe."));
		return;
	}
	tmbiTelemetryLog(QStringLiteral("save.ipc_sent"), telemetryContext);
	if (m_saveTimeoutTimer) {
		m_saveTimeoutTimer->start();
	}
	setStatus(QStringLiteral("Saving edits on %1 asset(s) (rev %2)…")
				  .arg(m_selectedRelativePaths.size())
				  .arg(m_draft.revision()));
}

void InjectorReviewDialog::handleMessage(const QByteArray& payload)
{
	if (m_shuttingDown) {
		return;
	}
	QJsonParseError err;
	const QJsonDocument doc = QJsonDocument::fromJson(payload, &err);
	if (err.error != QJsonParseError::NoError || !doc.isObject()) {
		tmbiProductLog(QStringLiteral("ipc.parse.fail"),
					   QStringLiteral("offset=%1 err=%2 bytes=%3")
						   .arg(err.offset)
						   .arg(err.errorString())
						   .arg(payload.size()));
		return;
	}

	const QJsonObject obj = doc.object();
	const QString op = obj.value(QStringLiteral("op")).toString();
	tmbiDiagTraceDialog(this, QStringLiteral("ipc.recv"),
						QStringLiteral("op=%1 bytes=%2").arg(op).arg(payload.size()));

	if (op == QString::fromUtf8(tmbi::kOpHelloAck)) {
		const int ver = obj.value(QStringLiteral("protocol_version")).toInt();
		m_handshakeOk = true;
		m_refreshButton->setEnabled(true);
		const QJsonObject rulesObj = obj.value(QStringLiteral("attention_rules")).toObject();
		if (!rulesObj.isEmpty()) {
			m_attentionRules = tmbi::ReviewAttentionRules::fromJson(rulesObj);
			if (m_attentionRules.schemaVersion != 1) {
				tmbiProductLog(QStringLiteral("ipc.hello_ack.attention"),
							   QStringLiteral("unsupported schema_version=%1 — using defaults")
								   .arg(m_attentionRules.schemaVersion));
				m_attentionRules = tmbi::defaultReviewAttentionRules();
			} else {
				tmbiProductLog(QStringLiteral("ipc.hello_ack.attention"),
							   QStringLiteral("schema=%1 loaded").arg(m_attentionRules.schemaVersion));
			}
		} else {
			m_attentionRules = tmbi::defaultReviewAttentionRules();
			tmbiProductLog(QStringLiteral("ipc.hello_ack.attention"),
						   QStringLiteral("missing — using defaults"));
		}
		tmbiProductLog(QStringLiteral("ipc.hello_ack"),
					   QStringLiteral("protocol=%1").arg(ver));
		setStatus(QStringLiteral("Handshake OK (protocol v%1). Loading sessions…").arg(ver));
		requestListSessions();
		return;
	}

	if (op == QString::fromUtf8(tmbi::kOpListSessionsResult)) {
		const QJsonArray sessions = obj.value(QStringLiteral("sessions")).toArray();
		const int blockedCount =
			obj.value(QStringLiteral("scene_id_confirmation_required_count")).toInt();
		tmbiProductLog(QStringLiteral("ipc.list_sessions"),
					   QStringLiteral("count=%1").arg(sessions.size()));
		if (sessions.isEmpty()) {
			m_productLabel->clear();
			m_draft = tmbi::MetadataModel();
			InjectorCompatibilityPaths::setSessionMintedBases({});
			m_selectedRelativePath.clear();
			m_selectedRelativePaths.clear();
			clearEditPanel();
			swapGalleryModel({});
			setStatus(blockedCount > 0
				? QStringLiteral("Connected — %1 package session(s) waiting for Confirm Scene IDs in the Injector app.")
					  .arg(blockedCount)
				: QStringLiteral("Connected — no package sessions yet. Open a zip in the Injector app."));
			return;
		}
		const QJsonObject last = sessions.last().toObject();
		const QString sessionId = last.value(QStringLiteral("session_id")).toString();
		const QString name = last.value(QStringLiteral("display_name")).toString();
		const int count = last.value(QStringLiteral("asset_count")).toInt();
		setStatus(QStringLiteral("%1 session(s). Loading \"%2\" (%3 assets)…")
					  .arg(sessions.size())
					  .arg(name)
					  .arg(count));
		requestFetchDraft(sessionId);
		return;
	}

	if (op == QString::fromUtf8(tmbi::kOpFetchDraftResult)) {
		const QJsonObject draftObj = obj.value(QStringLiteral("draft")).toObject();
		m_draft = tmbi::MetadataModel::fromJson(draftObj);
		m_dirty = false;
		m_saveInFlight = false;
		tmbiProductLog(QStringLiteral("ipc.fetch_draft"),
					   QStringLiteral("session=%1 assets=%2 rev=%3")
						   .arg(m_draft.sessionId())
						   .arg(m_draft.assets().size())
						   .arg(m_draft.revision()));
		m_productLabel->setText(
			QStringLiteral("%1 — %2 (%3 assets)  rev %4")
				.arg(m_draft.sessionId(), m_draft.productName())
				.arg(m_draft.assets().size())
				.arg(m_draft.revision()));
		swapGalleryModel(m_draft.assets());
		if (m_selectedRelativePaths.isEmpty() && !m_draft.assets().isEmpty()) {
			restoreGallerySelection(QStringList{m_draft.assets().first().relativePath});
		}
		refreshPathCompleters();
		int missingThumbs = 0;
		for (const tmbi::AssetDraft& asset : m_draft.assets()) {
			if (asset.thumbnailPath.isEmpty()) {
				++missingThumbs;
			}
		}
		setStatus(QStringLiteral("Draft loaded — %1 tile(s)%2. Edit fields, then press Save.")
					  .arg(m_draft.assets().size())
					  .arg(missingThumbs > 0
							   ? QStringLiteral(" (%1 missing thumbnail)").arg(missingThumbs)
							   : QString()));
		return;
	}

	if (op == QString::fromUtf8(tmbi::kOpSaveEditsResult)) {
		if (m_saveTimeoutTimer) {
			m_saveTimeoutTimer->stop();
		}
		m_saveInFlight = false;
		const bool ok = obj.value(QStringLiteral("ok")).toBool();
		const QString requestId = obj.value(QStringLiteral("request_id")).toString();
		const QString batchId = obj.value(QStringLiteral("edit_batch_id")).toString();
		const QString attemptId = obj.value(QStringLiteral("save_attempt_id")).toString();
		const bool correlated = !requestId.isEmpty() && requestId == m_pendingSaveRequestId
			&& batchId == m_pendingEditBatchId && attemptId == m_pendingSaveAttemptId;
		const QString resultContext =
			QStringLiteral("session=%1 request=%2 batch=%3 attempt=%4 correlated=%5 result_count=%6")
				.arg(m_draft.sessionId(), requestId, batchId, attemptId)
				.arg(correlated ? 1 : 0)
				.arg(obj.value(QStringLiteral("asset_results")).toArray().size());
		if (ok) {
			const qint64 rev = obj.value(QStringLiteral("revision")).toVariant().toLongLong();
			m_draft.setRevision(rev);
			m_productLabel->setText(
				QStringLiteral("%1 — %2 (%3 assets)  rev %4")
					.arg(m_draft.sessionId(), m_draft.productName())
					.arg(m_draft.assets().size())
					.arg(m_draft.revision()));
			if (m_contentTypeEdit) {
				m_baselineContentType = m_contentTypeEdit->text();
			}
			clearEditLock();
			m_lockToRestoreAfterFailedSave = EditLock::None;
			// Refresh unions from patched local draft — clearPending-on-stale-base made
			// removed tags reappear and blocked re-add (TMBI-109).
			if (!m_selectedRelativePaths.isEmpty()) {
				fillTagEditorsFromSelection(m_selectedRelativePaths, false);
			}
			setDirty(false);
			updateModeChrome();
			const int pathCount = obj.value(QStringLiteral("paths")).toArray().size();
			tmbiProductLog(QStringLiteral("ipc.save.ok"),
						   QStringLiteral("session=%1 rev=%2 paths=%3 first=%4")
							   .arg(m_draft.sessionId())
							   .arg(rev)
							   .arg(pathCount > 0 ? pathCount : 1)
							   .arg(obj.value(QStringLiteral("relative_path")).toString()));
			tmbiTelemetryLog(QStringLiteral("save.acknowledged"),
				resultContext + QStringLiteral(" authoritative_rev=%1 ui_result=success").arg(rev));
			if (m_closeIntent == CloseIntent::SubmitAfterSave) {
				setStatus(QStringLiteral("Saved (rev %1). Submitting…").arg(rev));
				beginSubmitAndClose();
			} else {
				setStatus(QStringLiteral("Saved (rev %1). Refreshing draft…").arg(rev));
				// Pull confirmed server draft so gallery badges + edit panel stay in sync
				// when navigating tiles (local-only update left badges stale).
				requestFetchDraft(m_draft.sessionId());
			}
		} else {
			const QString error = obj.value(QStringLiteral("error")).toString();
			tmbiTelemetryLog(QStringLiteral("save.rejected"),
				resultContext + QStringLiteral(" reason=%1 ui_result=failure")
					.arg(tmbi::telemetrySafeSummary(error)));
			tmbiProductLog(QStringLiteral("ipc.save.fail"),
						   QStringLiteral("err=%1 session=%2")
							   .arg(error, m_draft.sessionId()));
			setStatus(QStringLiteral("Save failed: %1").arg(error));
			if (m_closeIntent != CloseIntent::None) {
				m_closeIntent = CloseIntent::None;
				setStatus(QStringLiteral("Save failed: %1 — close cancelled.").arg(error));
			}
			if (error == QStringLiteral("stale_revision")) {
				m_lockToRestoreAfterFailedSave = EditLock::None;
				requestFetchDraft(m_draft.sessionId());
			} else {
				if (m_lockToRestoreAfterFailedSave != EditLock::None) {
					m_editLock = m_lockToRestoreAfterFailedSave;
					m_lockToRestoreAfterFailedSave = EditLock::None;
					applyEditLockUi();
				}
				setDirty(true);
				updateModeChrome();
			}
		}
		m_pendingSaveRequestId.clear();
		m_pendingEditBatchId.clear();
		m_pendingSaveAttemptId.clear();
		return;
	}

	if (op == QString::fromUtf8(tmbi::kOpSubmitReviewResult)) {
		m_submitInFlight = false;
		const bool ok = obj.value(QStringLiteral("ok")).toBool();
		if (ok) {
			const qint64 rev = obj.value(QStringLiteral("revision")).toVariant().toLongLong();
			tmbiProductLog(QStringLiteral("ipc.submit.ok"),
						   QStringLiteral("session=%1 submitted_rev=%2 skips=%3")
							   .arg(m_draft.sessionId())
							   .arg(rev)
							   .arg(m_pendingSkips.size()));
			m_pendingSkips.clear();
			setStatus(QStringLiteral("Review submitted (rev %1). Closing…").arg(rev));
			m_closeIntent = CloseIntent::None;
			shutdownReviewWindow();
		} else {
			const QString error = obj.value(QStringLiteral("error")).toString();
			m_closeIntent = CloseIntent::None;
			m_pendingSkips.clear();
			tmbiProductLog(QStringLiteral("ipc.submit.fail"),
						   QStringLiteral("err=%1 session=%2")
							   .arg(error, m_draft.sessionId()));
			setStatus(QStringLiteral("Submit failed: %1 — window kept open.").arg(error));
			if (error == QStringLiteral("stale_revision")) {
				requestFetchDraft(m_draft.sessionId());
			}
		}
		return;
	}

	if (op == QString::fromUtf8(tmbi::kOpError)) {
		const QString error = obj.value(QStringLiteral("error")).toString();
		tmbiProductLog(QStringLiteral("ipc.server_error"), error);
		if (m_submitInFlight || m_closeIntent != CloseIntent::None) {
			m_submitInFlight = false;
			m_closeIntent = CloseIntent::None;
		}
		setStatus(error == QStringLiteral("scene_id_confirmation_required")
			? QStringLiteral("Session unavailable — confirm Scene ID associations in the Injector app first.")
			: QStringLiteral("Server error: %1").arg(error));
		return;
	}

	tmbiProductLog(QStringLiteral("ipc.unknown_op"), QStringLiteral("op=%1").arg(op));
}

void InjectorReviewDialog::onSocketReadyRead()
{
	if (m_shuttingDown || !m_socket) {
		return;
	}
	const QByteArray chunk = m_socket->readAll();
	if (chunk.isEmpty()) {
		return;
	}

	if (auto payload = m_framing.tryReadMessage(chunk)) {
		handleMessage(*payload);
	}
	while (!m_shuttingDown) {
		auto more = m_framing.tryReadMessage(QByteArray());
		if (!more) {
			break;
		}
		handleMessage(*more);
	}
}

void InjectorReviewDialog::setStatus(const QString& text)
{
	if (m_statusLabel) {
		m_statusLabel->setText(text);
	}
}
