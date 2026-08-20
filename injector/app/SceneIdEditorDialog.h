#pragma once

#include "tmbi/MetadataModel.h"

#include <QDialog>
#include <QHash>
#include <QSet>
#include <QStringList>
#include <QVector>

class QComboBox;
class QLabel;
class QPushButton;
class QTableWidget;
class QTreeWidget;

/**
	App-side Scene ID gate: confirm mesh .dsf#fragment ↔ minted CompatibilityBase
	before categories / stock ObjectCompats finalize (TMBI-49).
*/
class SceneIdEditorDialog : public QDialog
{
	Q_OBJECT

public:
	explicit SceneIdEditorDialog(QWidget* parent = nullptr);

	/**
		Load product ObjectCompat proposals + minted base dropdowns.
		Returns false if there is nothing to edit (caller should skip the dialog).
	*/
	bool loadProposals(const QVector<tmbi::ObjectCompatibilityDraft>& proposals,
					   const QStringList& mintedBases,
					   const QString& productName,
					   const QVector<tmbi::AssetDraft>& assets,
					   const QHash<QString, QString>& baseOwners,
					   const QHash<QString, QString>& loaderBases = {},
					   const QSet<QString>& packageInternalRefs = {});

	/** Confirmed product pairs (REF may have been changed; needsReview cleared when REF set). */
	QVector<tmbi::ObjectCompatibilityDraft> confirmedPairs() const;
	/** Verified base path -> defining asset relative path. */
	QHash<QString, QString> confirmedBaseAssignments() const;
	/** Defining loader assets explicitly set to × / No compatibility. */
	QHash<QString, QStringList> explicitNoCompatibilitySceneIds() const;

	/** Persists window geometry; QDialog::reject() is public, so this stays public. */
	void reject() override;

protected:
	void accept() override;

private:
	void appendRow(const tmbi::ObjectCompatibilityDraft& row, bool baseline = true);
	void updateSummary();
	void updateRowChangeState(int row);
	void changeCounts(int* added, int* edited, int* removed) const;
	void removeSelectedRows();
	void useSelectedCandidate();

	QTableWidget* m_table = nullptr;
	QTreeWidget* m_candidateTree = nullptr;
	QLabel* m_summary = nullptr;
	QPushButton* m_removeButton = nullptr;
	QPushButton* m_useCandidateButton = nullptr;
	QStringList m_mintedBases;
	QHash<QString, QString> m_baseOwners;
	QHash<QString, QString> m_loaderBases;
	QHash<QString, QString> m_sceneIdOwners;
	QString m_productName;
	int m_originalRowCount = 0;
};
