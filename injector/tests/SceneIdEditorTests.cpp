#include "SceneIdEditorDialog.h"
#include "ContextRootInference.h"

#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHeaderView>
#include <QPushButton>
#include <QSettings>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTreeWidget>
#include <QUrl>
#include <QWheelEvent>

#include <iostream>

namespace {
bool check(bool condition, const char* message)
{
	if (!condition) std::cerr << message << '\n';
	return condition;
}

// A real package Content root so gate helpers can resolve package-internal refs.
struct Package {
	QTemporaryDir dir;
	QString contentRoot() const { return dir.path(); }
	void include(const QString& dsfPath)
	{
		QString rel = QUrl::fromPercentEncoding(dsfPath.toUtf8());
		rel.remove(0, 1); // strip leading '/'
		const QString full = QDir(contentRoot()).filePath(rel);
		QDir().mkpath(QFileInfo(full).absolutePath());
		QFile f(full);
		if (!f.open(QIODevice::WriteOnly)) {
			std::cerr << "could not stage fixture dsf\n";
		}
		f.close();
	}
};
}

int main(int argc, char** argv)
{
	QApplication app(argc, argv);
	bool ok = true;
	QTemporaryDir settingsRoot;
	QSettings::setDefaultFormat(QSettings::IniFormat);
	QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsRoot.path());
	QSettings(QStringLiteral("TurboMetaBot"), QStringLiteral("Injector")).clear();
	tmbi::AssetDraft asset;
	asset.relativePath = QStringLiteral("Top.duf");
	tmbi::AssetDraft::SceneNodeEvidence node;
	node.externalDsf = true;
	node.dsfPath = QStringLiteral("/data/V/Top.dsf");
	node.url = QStringLiteral("/data/V/Top.dsf#Top");
	asset.sceneNodes.append(node);

	tmbi::ObjectCompatibilityDraft proposal;
	proposal.value = node.url;
	proposal.ref = QStringLiteral("/Product/Top");
	proposal.confidence = 3;
	const QVector<tmbi::ObjectCompatibilityDraft> source{proposal};
	const QHash<QString, QString> owners{{proposal.ref, asset.relativePath}};
	const QSet<QString> topRefs{QStringLiteral("/data/V/Top.dsf")};

	SceneIdEditorDialog dialog;
	auto* candidateTree = dialog.findChild<QTreeWidget*>(QStringLiteral("sceneIdCandidateTree"));
	auto* candidatePane = dialog.findChild<QWidget*>(QStringLiteral("sceneIdCandidatePane"));
	auto* evidenceToggle = dialog.findChild<QPushButton*>(QStringLiteral("sceneIdEvidenceToggle"));
	ok &= check(candidateTree && candidatePane && evidenceToggle,
		"hierarchy controls were not discoverable");
	ok &= check(candidatePane && candidatePane->isHidden(),
		"hierarchy evidence was not collapsed by default");
	ok &= check(evidenceToggle && evidenceToggle->text().startsWith(QStringLiteral("Show")),
		"collapsed hierarchy toggle did not offer Show");
	ok &= check(dialog.loadProposals(source, {proposal.ref}, QStringLiteral("Product"), {asset},
		owners, {}, topRefs),
		"editor did not load canonical proposal");
	ok &= check(dialog.confirmedPairs().size() == 1
		&& dialog.confirmedPairs().first().value == proposal.value
		&& dialog.confirmedPairs().first().ref == proposal.ref,
		"unchanged editor outcome was not stable");

	auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("sceneIdVerifiedTable"));
	ok &= check(table && table->rowCount() == 1, "verified table fixture missing");
	if (table && candidateTree) {
		for (int c = 0; c < table->columnCount(); ++c) {
			ok &= check(table->horizontalHeader()->sectionResizeMode(c) == QHeaderView::Interactive,
				"verified mapping column was not interactively resizable");
		}
		for (int c = 0; c < candidateTree->columnCount(); ++c) {
			ok &= check(candidateTree->header()->sectionResizeMode(c) == QHeaderView::Interactive,
				"hierarchy evidence column was not interactively resizable");
		}
		table->horizontalHeader()->resizeSection(0, 333);
		candidateTree->header()->resizeSection(1, 444);
	}
	if (table) {
		ok &= check(table->item(0, 0)->background().style() == Qt::NoBrush
			&& table->item(0, 2)->background().style() == Qt::NoBrush,
			"unchanged mapping rows received an opaque background");
		auto* combo = qobject_cast<QComboBox*>(table->cellWidget(0, 1));
		ok &= check(combo != nullptr, "compatibility selector missing");
		if (combo) {
			const int original = combo->currentIndex();
			QWheelEvent wheel(QPointF(4, 4), QPointF(4, 4), QPoint(), QPoint(0, -120),
				Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
			QCoreApplication::sendEvent(combo, &wheel);
			ok &= check(combo->currentIndex() == original,
				"mouse wheel changed a closed CompatibilityBase selector");
			combo->setCurrentIndex(0); // intentional explicit None
			ok &= check(table->item(0, 3)->text().contains(QStringLiteral("CHANGED")),
				"intentional mapping edit was not visibly marked");
			ok &= check(!table->item(0, 3)->text().contains(QStringLiteral("Â")),
				"Needs review column shows mojibake");
			combo->setCurrentIndex(original);
			ok &= check(!table->item(0, 3)->text().contains(QStringLiteral("CHANGED")),
				"reverting mapping did not clear changed state");
			ok &= check(table->item(0, 0)->background().style() == Qt::NoBrush,
				"reverting mapping left an opaque row background");
			combo->setCurrentIndex(0);
		}
		ok &= check(dialog.confirmedPairs().isEmpty(), "partial/None outcome retained a mapping");
		const auto declined = dialog.explicitNoCompatibilitySceneIds();
		ok &= check(declined.value(asset.relativePath) == QStringList{proposal.value},
			"explicit None Scene ID/owner was not retained");
		table->removeRow(0); // deletion/accepted-empty data outcome
		ok &= check(dialog.confirmedPairs().isEmpty(), "deleted row remained verified");
	}

	dialog.reject();
	ok &= check(dialog.result() == QDialog::Rejected, "Cancel was not distinct from acceptance");
	ok &= check(source.size() == 1 && source.first().ref == proposal.ref,
		"Cancel mutated the caller's proposal set");

	// Reopen a persisted declined row: it must remain visible as None and retain its owner.
	asset.compatibilityExplicitNone = true;
	asset.compatibilityExplicitNoneSceneIds = {proposal.value};
	SceneIdEditorDialog reopened;
	auto* reopenedTable = reopened.findChild<QTableWidget*>(QStringLiteral("sceneIdVerifiedTable"));
	auto* reopenedTree = reopened.findChild<QTreeWidget*>(QStringLiteral("sceneIdCandidateTree"));
	auto* reopenedPane = reopened.findChild<QWidget*>(QStringLiteral("sceneIdCandidatePane"));
	ok &= check(reopenedTable && reopenedTable->columnWidth(0) == 333,
		"verified table width did not persist across openings");
	ok &= check(reopenedTree && reopenedTree->columnWidth(1) == 444,
		"hierarchy table width did not persist across openings");
	ok &= check(reopenedPane && reopenedPane->isHidden(),
		"reopened hierarchy evidence was not collapsed by default");
	ok &= check(reopened.loadProposals({}, {proposal.ref}, QStringLiteral("Product"), {asset},
		owners, {}, topRefs),
		"reopened explicit-None editor did not load");
	ok &= check(reopened.confirmedPairs().isEmpty(), "reopened None became a verified mapping");
	ok &= check(reopened.explicitNoCompatibilitySceneIds().value(asset.relativePath)
			== QStringList{proposal.value}, "reopened None lost Scene ID ownership");

	// A shared Scene ID remains one mapping row, but selecting the prop loader's
	// candidate must transfer the row and defining base ownership to that prop.
	tmbi::MetadataModel shared;
	shared.setProductName(QStringLiteral("Classy Collar for Daz"));
	Package sharedPkg;
	sharedPkg.include(node.dsfPath);
	shared.setContentRoot(sharedPkg.contentRoot());
	tmbi::AssetDraft wearable;
	wearable.relativePath = QStringLiteral("People/G8F/Classy Collar Extra G8F Wearable.duf");
	wearable.sceneNodes.append(node);
	tmbi::AssetDraft prop = wearable;
	prop.relativePath = QStringLiteral("Props/Kananav/Classy Collar Extra Prop.duf");
	shared.assets() = {wearable, prop};
	tmbi::inferContextRoots(&shared);
	const auto candidates = tmbi::sceneIdBaseCandidates(shared);
	const QString propBase = QStringLiteral("/Classy Collar for Daz/Classy Collar Extra Prop");
	SceneIdEditorDialog sharedDialog;
	ok &= check(sharedDialog.loadProposals(shared.objectCompatibilities(), candidates.bases,
		shared.productName(), shared.assets(), candidates.baseOwners, candidates.loaderBases,
		tmbi::packageInternalDsfRefs(shared)),
		"shared-loader editor did not load");
	auto* sharedTree = sharedDialog.findChild<QTreeWidget*>(QStringLiteral("sceneIdCandidateTree"));
	auto* useCandidate =
		sharedDialog.findChild<QPushButton*>(QStringLiteral("sceneIdUseCandidateButton"));
	QTreeWidgetItem* propNode = nullptr;
	if (sharedTree) {
		for (int i = 0; i < sharedTree->topLevelItemCount(); ++i) {
			auto* loaderItem = sharedTree->topLevelItem(i);
			if (loaderItem->text(0) == prop.relativePath && loaderItem->childCount() > 0) {
				propNode = loaderItem->child(0);
				break;
			}
		}
	}
	ok &= check(propNode && useCandidate, "prop hierarchy candidate was unavailable");
	if (propNode && useCandidate) {
		sharedTree->setCurrentItem(propNode);
		useCandidate->click();
	}
	auto* sharedTable =
		sharedDialog.findChild<QTableWidget*>(QStringLiteral("sceneIdVerifiedTable"));
	auto* sharedCombo = sharedTable && sharedTable->rowCount() == 1
		? qobject_cast<QComboBox*>(sharedTable->cellWidget(0, 1)) : nullptr;
	ok &= check(sharedCombo && sharedCombo->currentData().toString() == propBase,
		"Use selected candidate did not transfer the shared Scene ID to the prop base");
	ok &= check(sharedDialog.confirmedBaseAssignments().value(propBase) == prop.relativePath,
		"confirmed prop base lost defining loader ownership");

	// TMBI-185: an orchestration loader holding a piece's base (review state) must
	// not own the confirmed row. Ownership follows the Scene ID's proposed loader,
	// so the suit base must land on the actual geometry loader, not the outfit preset.
	tmbi::AssetDraft outfitLoader;
	outfitLoader.relativePath = QStringLiteral("Sora Outfit.duf");
	tmbi::AssetDraft::SceneNodeEvidence suitNode;
	suitNode.externalDsf = true;
	suitNode.dsfPath =
		QStringLiteral("/data/SynfulMindz/SoraG8F/sorasuitg8f_5694.dsf");
	suitNode.url =
		QStringLiteral("/data/SynfulMindz/SoraG8F/sorasuitg8f_5694.dsf#sorasuitg8f_5694");
	suitNode.contextRootState = QStringLiteral("review");
	outfitLoader.sceneNodes.append(suitNode);
	outfitLoader.compatibilityBase = QStringLiteral("/Sora Outfit G8F/Sora Suit");

	tmbi::AssetDraft suitLoader;
	suitLoader.relativePath = QStringLiteral("Sora Suit.duf");
	tmbi::AssetDraft::SceneNodeEvidence suitRoot = suitNode;
	suitRoot.contextRootState = QStringLiteral("proposed");
	suitLoader.sceneNodes.append(suitRoot);

	tmbi::ObjectCompatibilityDraft suitProposal;
	suitProposal.value = suitNode.url;
	suitProposal.ref = QStringLiteral("/Sora Outfit G8F/Sora Suit");
	const QVector<tmbi::ObjectCompatibilityDraft> soraSource{suitProposal};
	const QHash<QString, QString> soraOwners{
		{suitProposal.ref, outfitLoader.relativePath}};
	const QSet<QString> soraRefs{suitNode.dsfPath};

	SceneIdEditorDialog soraDialog;
	ok &= check(soraDialog.loadProposals(soraSource, {suitProposal.ref},
		QStringLiteral("Sora Outfit G8F"), {outfitLoader, suitLoader}, soraOwners, {}, soraRefs),
		"orchestration-loader editor did not load");
	ok &= check(soraDialog.confirmedPairs().size() == 1
			&& soraDialog.confirmedPairs().first().ref == suitProposal.ref,
		"orchestration-loader confirmed pair was not stable");
	ok &= check(soraDialog.confirmedBaseAssignments().value(suitProposal.ref)
			== suitLoader.relativePath,
		"orchestration loader captured a confirmed piece's base (TMBI-185)");
	return ok ? 0 : 1;
}
