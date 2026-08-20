#pragma once

#include "VendorCatalog.h"

#include <QMainWindow>
#include <QStringList>

class QCheckBox;
class QComboBox;
class QCloseEvent;
class QLabel;
class QLineEdit;
class QListWidget;
class QMimeData;
class QPushButton;
class SessionServer;
class SessionStore;

class MainWindow : public QMainWindow
{
	Q_OBJECT

public:
	explicit MainWindow(QWidget* parent = nullptr);

protected:
	void dragEnterEvent(QDragEnterEvent* event) override;
	void dragMoveEvent(QDragMoveEvent* event) override;
	void dropEvent(QDropEvent* event) override;
	void closeEvent(QCloseEvent* event) override;

private:
	void refreshStatus();
	void refreshSessionList();
	void onOpenZipClicked();
	void onBuildClicked();
	void onRulesViewerClicked();
	void onBrowseProductImage();
	void onClearProductImage();
	void onApplyProductImage();
	void onGenerateSkuClicked();
	void updateProductImagePreview(const QString& stagedJpegPath);
	/** Apply current product-image field to session (local or URL). */
	bool applyProductImageToSession(const QString& sessionId, QString* errorOut);
	/** Fill vendor/SKU/name from DIM zip filename when it matches. */
	void applyParsedZipName(const QString& zipPath);
	tmbi::ProductIdentityInput currentIdentity(QString* errorOut) const;
	/** Ingest one zip; shows a warning dialog on failure. Returns true on success. */
	bool ingestZipPath(const QString& zipPath);
	/** Process paths only after the native/OLE drop callback has returned. */
	void processDroppedPaths(const QStringList& images, const QStringList& zips);
	static QStringList zipPathsFromMime(const QMimeData* mime);
	static QStringList imagePathsFromMime(const QMimeData* mime);
	static bool mimeHasProductImageDrop(const QMimeData* mime);

	void saveIntakeDefaults() const;
	void restoreIntakeDefaults();
	void connectIntakePersistence();

	SessionStore* m_store = nullptr;
	SessionServer* m_server = nullptr;
	tmbi::VendorCatalog m_vendors;
	QLabel* m_statusLabel = nullptr;
	QLabel* m_clientsLabel = nullptr;
	QLabel* m_packLabel = nullptr;
	QComboBox* m_vendorCombo = nullptr;
	QLineEdit* m_skuEdit = nullptr;
	QPushButton* m_generateSkuButton = nullptr;
	QLineEdit* m_productNameEdit = nullptr;
	QLineEdit* m_artistsEdit = nullptr;
	QLineEdit* m_productImageEdit = nullptr;
	QLabel* m_productImagePreview = nullptr;
	QPushButton* m_browseImageButton = nullptr;
	QPushButton* m_applyImageButton = nullptr;
	QPushButton* m_clearImageButton = nullptr;
	QLabel* m_sessionSummary = nullptr;
	QListWidget* m_assetList = nullptr;
	QPushButton* m_openZipButton = nullptr;
	QPushButton* m_openLogsButton = nullptr;
	QCheckBox* m_gzipAssetsCheck = nullptr;
	QPushButton* m_buildButton = nullptr;
	bool m_restoringIntake = false;
	bool m_dropProcessing = false;
};
