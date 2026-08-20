#pragma once

#include <QDialog>

#include "tmbi/Framing.h"
#include "tmbi/MetadataModel.h"
#include "tmbi/ReviewAttention.h"

class InjectorAssetGalleryDelegate;
class InjectorAssetGalleryListDelegate;
class InjectorAssetGalleryModel;
class InjectorGalleryFilterProxy;
class InjectorTagListEditor;
class QAbstractItemView;
class QCheckBox;
class QCompleter;
class QEvent;
class QFrame;
class QGroupBox;
class QLabel;
class QLineEdit;
class QListView;
class QLocalSocket;
class QPushButton;
class QStackedWidget;
class QStringListModel;
class QTreeView;
class QTreeWidget;
class QTreeWidgetItem;
class QTimer;

/**
	Review dialog: connect to Injector app, fetch draft, thumbnail gallery +
	metadata edit panel. Edits commit only via an explicit Save button
	(no autosave). Closing the window submits the review (user close only;
	Studio exit abandons).

	Modeless and parented to DzMainWindow. Lifetime is owned by C++
	(InjectorInstanceRegistry), never by the launcher script — see
	docs/PLUGIN_LIFETIME.md.

	Gallery rebinds by model swap (never mutate a bound model; never
	processEvents while bound). One-field-at-a-time edit lock + list
	add/delete (DesignContract §1.1 / TMBI-104).
*/
class InjectorReviewDialog : public QDialog
{
	Q_OBJECT

public:
	explicit InjectorReviewDialog(QWidget* parent = nullptr);
	~InjectorReviewDialog() override;

	Q_INVOKABLE void showReview();
	/** Dispose of this window now (used by throwaway script-probe dialogs). */
	Q_INVOKABLE void closeReview();

	Q_INVOKABLE int getPluginApiRevision() const;
	Q_INVOKABLE static int productApiRevision();

	/** Focus an open review window, or create one. Preferred launcher entry. */
	Q_INVOKABLE static bool launchReviewDialog();
	Q_INVOKABLE static bool focusReviewDialogIfOpen();
	/** Instance entry for QtScript builds that do not expose static Q_INVOKABLE. */
	Q_INVOKABLE bool openReviewDialog();

	Q_INVOKABLE static void setDiagnosticTraceEnabled(bool enabled);
	Q_INVOKABLE static bool diagnosticTraceEnabled();

	/** A window the operator can still see and reuse. */
	bool isOpenReviewInstance() const;
	QString diagnosticTraceContext() const;

	/** Registry entry point: release host resources without destroying the object. */
	void shutdownReviewWindow();

protected:
	void closeEvent(QCloseEvent* event) override;
	void reject() override;
	bool eventFilter(QObject* watched, QEvent* event) override;

private:
	enum class CloseIntent {
		None,
		SubmitAfterSave,
		SubmitNow
	};

	enum class GalleryMode {
		Tiles = 0,
		List = 1
	};

	enum class EditLock {
		None = 0,
		ContentType,
		Categories,
		Compatibilities
	};

	enum class DirtyPromptResult {
		Discard,
		SaveAndSwitch,
		Cancel
	};

	/** Dirty-field patch for Save (keys present = write; absent = leave per-asset). */
	struct DirtyFieldPatch {
		bool hasContentType = false;
		QString contentType;
		QStringList categoriesAdd;
		QStringList categoriesRemove;
		QStringList compatibilitiesAdd;
		QStringList compatibilitiesRemove;
		bool isEmpty() const
		{
			return !hasContentType && categoriesAdd.isEmpty()
				   && categoriesRemove.isEmpty() && compatibilitiesAdd.isEmpty()
				   && compatibilitiesRemove.isEmpty();
		}
	};

	Qt::WindowFlags defaultReviewWindowFlags() const;
	void requestReviewClose();
	void beginSubmitAndClose();
	void sendSubmitReview();
	/** Soft gate: summarize attention; return true to submit (with optional skips). */
	bool promptAttentionBeforeSubmit(QVector<tmbi::AttentionFinding>* outSkips);
	void releaseSocket();
	void releaseGalleryModel();
	/** Build a fresh model, swap onto the view, release the previous synchronously. */
	void swapGalleryModel(const QVector<tmbi::AssetDraft>& assets);
	void bindGallerySelectionModel(QAbstractItemView* view);
	QAbstractItemView* activeGalleryView() const;
	void setGalleryMode(GalleryMode mode);
	void onTileViewClicked();
	void onListViewClicked();
	void onTileSortContextMenu(const QPoint& pos);
	void applyGallerySort(int column, Qt::SortOrder order, bool restoreStickySelection = true);
	void onListSortIndicatorChanged(int logicalIndex, Qt::SortOrder order);

	void rebuildFolderTree(const QVector<tmbi::AssetDraft>& assets);
	void applyFolderFilter(bool restoreSelection);
	void onFolderTreeSelectionChanged();
	void onIncludeSubfoldersToggled(bool checked);
	QTreeWidgetItem* findFolderItem(QTreeWidgetItem* parent, const QString& folderPath) const;

	void connectToApp();
	void onSocketConnected();
	void onSocketDisconnected();
	void onSocketError();
	void onSocketReadyRead();
	void handleMessage(const QByteArray& payload);
	void requestListSessions();
	void requestFetchDraft(const QString& sessionId);
	void setStatus(const QString& text);

	void onGallerySelectionChanged();
	void onSelectAllVisible();
	void onSelectNoneVisible();
	void onInvertVisibleSelection();
	void onScalarEdited();
	void onTagPendingChanged();
	void onCategoriesBrowseRequested();
	void onCompatibilitiesBrowseRequested();
	void onContentTypeBrowseRequested();
	void syncSessionMintedCompatBases();
	void refreshPathCompleters();
	void ensureCategoryCompletionPaths();
	void onSaveClicked();
	void setDirty(bool dirty);
	DirtyPromptResult promptDirtyEditAction(const QString& context);
	/**
		TMBI-110: when a dirty field lock is active, Save/Discard/Cancel before selection or
		folder changes. Returns true if the caller may proceed.
	*/
	bool gateSelectionChange(const QString& context);
	bool confirmDiscardIfDirty();
	bool promptCloseWithDirtyEdits();

	bool isSelectionFrozenByEdit() const;

	void clearEditPanel();
	void syncEditPanelFromSelection(bool keepLockedField);
	void fillScalarFieldsFromSelection(const QStringList& relativePaths, bool keepLockedField);
	void fillTagEditorsFromSelection(const QStringList& relativePaths, bool keepLockedField);
	void applyDirtyPatchToLocalDraft(const QStringList& relativePaths, const DirtyFieldPatch& patch);
	bool buildDirtyPatch(DirtyFieldPatch* outPatch) const;
	void refreshDirtyState();
	bool requestEditLock(EditLock lock);
	void queueEditLock(EditLock lock);
	void clearEditLock();
	void applyEditLockUi();
	void updateModeChrome();
	void updateFieldLockChrome();
	void focusLockedEditor();
	QStringList selectedGalleryPaths() const;
	bool restoreGallerySelection(const QStringList& relativePaths, bool syncEditPanel = true);
	bool selectGalleryPath(const QString& relativePath);
	tmbi::AssetDraft* selectedAsset();
	const tmbi::AssetDraft* selectedAsset() const;
	tmbi::AssetDraft* assetByPath(const QString& relativePath);
	static QStringList sortedUnique(const QStringList& values);
	QStringList unionCategories(const QStringList& relativePaths) const;
	QStringList unionCompatibilities(const QStringList& relativePaths) const;

	QLabel* m_statusLabel = nullptr;
	QLabel* m_productLabel = nullptr;
	QTreeWidget* m_folderTree = nullptr;
	QCheckBox* m_includeSubfoldersCheck = nullptr;
	QStackedWidget* m_galleryStack = nullptr;
	QListView* m_tileView = nullptr;
	QTreeView* m_listView = nullptr;
	InjectorAssetGalleryModel* m_galleryModel = nullptr;
	InjectorGalleryFilterProxy* m_galleryProxy = nullptr;
	InjectorAssetGalleryDelegate* m_galleryDelegate = nullptr;
	InjectorAssetGalleryListDelegate* m_listDelegate = nullptr;
	QPushButton* m_selectAllButton = nullptr;
	QPushButton* m_selectNoneButton = nullptr;
	QPushButton* m_invertSelectionButton = nullptr;
	QPushButton* m_tileModeButton = nullptr;
	QPushButton* m_listModeButton = nullptr;
	QLabel* m_selectionCountLabel = nullptr;
	QWidget* m_selectPane = nullptr;
	QWidget* m_folderPane = nullptr;
	QWidget* m_galleryPane = nullptr;
	QGroupBox* m_editBox = nullptr;
	QWidget* m_contentTypeSection = nullptr;
	QWidget* m_categoriesSection = nullptr;
	QWidget* m_compatibilitiesSection = nullptr;

	QLabel* m_pathLabel = nullptr;
	QLabel* m_confidenceLabel = nullptr;
	QLabel* m_provenanceLabel = nullptr;
	QLabel* m_conflictsLabel = nullptr;
	QLineEdit* m_contentTypeEdit = nullptr;
	QPushButton* m_contentTypeBrowseButton = nullptr;
	QCompleter* m_contentTypeCompleter = nullptr;
	QStringListModel* m_contentTypeCompletionModel = nullptr;
	InjectorTagListEditor* m_categoriesEdit = nullptr;
	InjectorTagListEditor* m_compatibilitiesEdit = nullptr;
	QLineEdit* m_compatBaseEdit = nullptr;
	QPushButton* m_saveButton = nullptr;
	QTimer* m_saveTimeoutTimer = nullptr;

	QPushButton* m_connectButton = nullptr;
	QPushButton* m_refreshButton = nullptr;
	QLocalSocket* m_socket = nullptr;
	tmbi::Framing m_framing;
	tmbi::MetadataModel m_draft;
	/** Edit-panel focus path (single-select). Empty when 0 or 2+ selected. */
	QString m_selectedRelativePath;
	/** Sticky multi-select identity (relative paths); survives model swap / filters. */
	QStringList m_selectedRelativePaths;
	/** Scalar baselines when the lock was taken / panel loaded. */
	QString m_baselineContentType;
	EditLock m_editLock = EditLock::None;
	bool m_editLockPromptOpen = false;
	/** Restore this lock if Save fails after we unlocked for select-mode chrome. */
	EditLock m_lockToRestoreAfterFailedSave = EditLock::None;
	/** Content/-relative folder prefix; empty = All assets. */
	QString m_folderFilter;
	bool m_includeSubfolders = true;
	bool m_handshakeOk = false;
	bool m_shuttingDown = false;
	bool m_loadingEditPanel = false;
	bool m_dirty = false;
	bool m_saveInFlight = false;
	QString m_pendingSaveRequestId;
	QString m_pendingEditBatchId;
	QString m_pendingSaveAttemptId;
	bool m_submitInFlight = false;
	bool m_suppressSelectionChange = false;
	bool m_suppressFolderChange = false;
	bool m_suppressSortIndicatorSync = false;
	/** Shared tile/list sort (PathColumn = 1). */
	int m_gallerySortColumn = 1;
	Qt::SortOrder m_gallerySortOrder = Qt::AscendingOrder;
	CloseIntent m_closeIntent = CloseIntent::None;
	QVector<tmbi::AttentionFinding> m_pendingSkips;
	tmbi::ReviewAttentionRules m_attentionRules = tmbi::defaultReviewAttentionRules();
};
