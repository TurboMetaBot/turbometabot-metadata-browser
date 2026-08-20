#include "DimPackager.h"

#include "miniz.h"

#include <QCoreApplication>
#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <iostream>

namespace {

bool check(bool condition, const char* message)
{
	if (!condition) {
		std::cerr << message << '\n';
	}
	return condition;
}

tmbi::AssetDraft asset(const QString& path, const QString& base = {})
{
	tmbi::AssetDraft out;
	out.relativePath = path;
	out.contentType = QStringLiteral("Actor/Character");
	out.compatibilityBase = base;
	return out;
}

tmbi::ObjectCompatibilityDraft mapping(const QString& value, const QString& ref)
{
	tmbi::ObjectCompatibilityDraft out;
	out.value = value;
	out.ref = ref;
	out.provenance = QStringLiteral("context_root.operator_confirm");
	return out;
}

QDomDocument buildAndRead(const tmbi::MetadataModel& draft,
	const QString& contentRoot, const QString& outputRoot, bool* ok)
{
	QDir().mkpath(outputRoot);
	tmbi::PackageBuildOptions options;
	options.vendorCode = QStringLiteral("FREE");
	options.sku = QStringLiteral("161");
	const auto result = tmbi::buildDimPackage(draft, contentRoot, outputRoot, {}, options);
	*ok &= check(result.ok, "DIM writer failed");
	QFile file(result.supportDsxPath);
	*ok &= check(file.open(QIODevice::ReadOnly), "Support DSX was not readable");
	QDomDocument doc;
	const auto parseResult = doc.setContent(&file);
	*ok &= check(static_cast<bool>(parseResult), "Support DSX was not valid XML");
	return doc;
}

int countElements(const QDomDocument& doc, const QString& tag)
{
	return doc.elementsByTagName(tag).size();
}

bool hasObjectCompat(const QDomDocument& doc, const QString& value, const QString& ref)
{
	const auto rows = doc.elementsByTagName(QStringLiteral("ObjectCompatibility"));
	for (int i = 0; i < rows.size(); ++i) {
		const auto el = rows.at(i).toElement();
		if (el.attribute(QStringLiteral("VALUE")) == value
			&& el.attribute(QStringLiteral("REF")) == ref) {
			return true;
		}
	}
	return false;
}

bool zipContains(const QString& zipPath, const QString& entryName)
{
	mz_zip_archive zip;
	mz_zip_zero_struct(&zip);
	const QByteArray native = QFile::encodeName(QDir::toNativeSeparators(zipPath));
	if (!mz_zip_reader_init_file(&zip, native.constData(), 0)) {
		return false;
	}
	const QByteArray entry = entryName.toUtf8();
	const bool found = mz_zip_reader_locate_file(&zip, entry.constData(), nullptr, 0) >= 0;
	mz_zip_reader_end(&zip);
	return found;
}

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	QTemporaryDir temp;
	bool ok = check(temp.isValid(), "temporary directory unavailable");
	const QString content = QDir(temp.path()).filePath(QStringLiteral("Content"));
	QDir().mkpath(QDir(content).filePath(QStringLiteral("Props/Test")));
	for (const QString& name : {QStringLiteral("Main.duf"), QStringLiteral("Set.duf")}) {
		QFile file(QDir(content).filePath(QStringLiteral("Props/Test/") + name));
		ok &= check(file.open(QIODevice::WriteOnly), "fixture DUF could not be created");
		file.write("{}\n");
	}

	tmbi::MetadataModel draft;
	draft.setProductName(QStringLiteral("Fixture Product"));
	draft.setStoreId(QStringLiteral("FREE"));
	draft.setProductToken(QStringLiteral("161"));
	draft.setGlobalId(QStringLiteral("11111111-1111-1111-1111-111111111111"));
	draft.assets().append(asset(QStringLiteral("Props/Test/Main.duf"),
		QStringLiteral("/Fixture Product/Main")));
	// Suppressed/visible candidate: no base and no pair, therefore it must not leak.
	draft.assets().append(asset(QStringLiteral("Props/Test/Set.duf")));
	draft.objectCompatibilities().append(mapping(
		QStringLiteral("/data/V/Fixture/Main.dsf#Main"), QStringLiteral("/Fixture Product/Main")));

	auto doc = buildAndRead(draft, content, QDir(temp.path()).filePath(QStringLiteral("default")), &ok);
	ok &= check(countElements(doc, QStringLiteral("ObjectCompatibility")) == 1,
		"default verified mapping count was wrong");
	ok &= check(countElements(doc, QStringLiteral("CompatibilityBase")) == 1,
		"untouched optional candidate leaked a base");

	// Declining only a composite child retains the verified main-root output.
	draft.assets()[0].compatibilityExplicitNoneSceneIds = {
		QStringLiteral("/data/V/Fixture/Buckle.dsf#Buckle")};
	doc = buildAndRead(draft, content, QDir(temp.path()).filePath(QStringLiteral("child-none")), &ok);
	ok &= check(countElements(doc, QStringLiteral("ObjectCompatibility")) == 1
		&& countElements(doc, QStringLiteral("CompatibilityBase")) == 1,
		"child-only None removed or duplicated the retained main-root output");
	draft.assets()[0].compatibilityExplicitNoneSceneIds.clear();

	// An explicitly promoted composite child is authoritative despite default suppression.
	draft.assets()[1].compatibilityBase = QStringLiteral("/Fixture Product/Promoted Child");
	draft.objectCompatibilities().append(mapping(
		QStringLiteral("/data/V/Fixture/Buckle.dsf#Buckle"),
		QStringLiteral("/Fixture Product/Promoted Child")));
	doc = buildAndRead(draft, content, QDir(temp.path()).filePath(QStringLiteral("promoted-child")), &ok);
	ok &= check(hasObjectCompat(doc, QStringLiteral("/data/V/Fixture/Buckle.dsf#Buckle"),
		QStringLiteral("/Fixture Product/Promoted Child")),
		"operator-promoted composite child was not emitted");

	draft.objectCompatibilities().removeLast();

	// Explicit override: ownership/base moves to the set loader and the exact pair follows it.
	draft.assets()[0].compatibilityBase.clear();
	draft.assets()[1].compatibilityBase = QStringLiteral("/Fixture Product/Set");
	draft.objectCompatibilities()[0].ref = QStringLiteral("/Fixture Product/Set");
	doc = buildAndRead(draft, content, QDir(temp.path()).filePath(QStringLiteral("override")), &ok);
	ok &= check(hasObjectCompat(doc, QStringLiteral("/data/V/Fixture/Main.dsf#Main"),
		QStringLiteral("/Fixture Product/Set")), "operator override was not emitted exactly");
	ok &= check(countElements(doc, QStringLiteral("CompatibilityBase")) == 1,
		"override emitted stale or candidate bases");

	// Explicit None/deletion and accepted-empty both mean no pair and no base.
	draft.assets()[1].compatibilityBase.clear();
	draft.assets()[1].compatibilityExplicitNone = true;
	draft.assets()[1].compatibilityExplicitNoneSceneIds = {
		QStringLiteral("/data/V/Fixture/Main.dsf#Main")};
	draft.objectCompatibilities().clear();
	const tmbi::MetadataModel reopenedDraft = tmbi::MetadataModel::fromJson(draft.toJson());
	ok &= check(reopenedDraft.assets()[1].compatibilityExplicitNoneSceneIds
			== draft.assets()[1].compatibilityExplicitNoneSceneIds,
		"explicit None was lost before writer reopen");
	doc = buildAndRead(reopenedDraft, content, QDir(temp.path()).filePath(QStringLiteral("empty")), &ok);
	ok &= check(countElements(doc, QStringLiteral("ObjectCompatibility")) == 0,
		"accepted-empty mapping set emitted ObjectCompatibility");
	ok &= check(countElements(doc, QStringLiteral("CompatibilityBase")) == 0,
		"explicit None emitted CompatibilityBase");

	// TMBI-173: the final writer is an independent integrity boundary.
	tmbi::MetadataModel invalidCategoryDraft = reopenedDraft;
	invalidCategoryDraft.assets()[0].categories = {QStringLiteral("/Other/Invalid")};
	tmbi::PackageBuildOptions invalidCategoryOptions;
	invalidCategoryOptions.vendorCode = QStringLiteral("FREE");
	invalidCategoryOptions.sku = QStringLiteral("173");
	const auto invalidCategoryBuild = tmbi::buildDimPackage(invalidCategoryDraft, content,
		QDir(temp.path()).filePath(QStringLiteral("invalid-category")), {}, invalidCategoryOptions);
	ok &= check(!invalidCategoryBuild.ok
		&& invalidCategoryBuild.error.contains(QStringLiteral("must start with /Default/")),
		"final writer accepted a category outside /Default/");

	// TMBI-143: a stale prior stage must be removed before a later package is built.
	const QString staleOutput = QDir(temp.path()).filePath(QStringLiteral("stale-stage"));
	const QString staleFile = QDir(staleOutput).filePath(
		QStringLiteral("dim_root/Content/Stale/ghost.txt"));
	QDir().mkpath(QFileInfo(staleFile).absolutePath());
	{
		QFile file(staleFile);
		ok &= check(file.open(QIODevice::WriteOnly), "stale-stage fixture could not be created");
		file.write("must not ship\n");
	}
	tmbi::PackageBuildOptions staleOptions;
	staleOptions.vendorCode = QStringLiteral("FREE");
	staleOptions.sku = QStringLiteral("143");
	const auto staleBuild =
		tmbi::buildDimPackage(reopenedDraft, content, staleOutput, {}, staleOptions);
	ok &= check(staleBuild.ok, "clean rebuild after a stale stage failed");
	ok &= check(!QFileInfo::exists(staleFile), "stale file survived staging-root cleanup");
	ok &= check(!zipContains(staleBuild.zipPath, QStringLiteral("Content/Stale/ghost.txt")),
		"stale file entered the rebuilt DIM zip");

	// TMBI-185: vendor LOCAL_USER Support metadata must not ship beside generated RENDEROSITY triad.
	const QString foreignSupportDir = QDir(content).filePath(QStringLiteral("Runtime/Support"));
	QDir().mkpath(foreignSupportDir);
	{
		const QString foreignDsx = QDir(foreignSupportDir).filePath(
			QStringLiteral("LOCAL_USER_Fixture.dsx"));
		QFile file(foreignDsx);
		ok &= check(file.open(QIODevice::WriteOnly), "foreign support fixture could not be created");
		file.write("<?xml version=\"1.0\"?><ContentDBInstall><Category VALUE=\"/Default/Saved Files/X\"/></ContentDBInstall>");
		const QString foreignDsa = QDir(foreignSupportDir).filePath(
			QStringLiteral("LOCAL_USER_Fixture.dsa"));
		QFile dsa(foreignDsa);
		ok &= check(dsa.open(QIODevice::WriteOnly), "foreign support dsa fixture could not be created");
		dsa.write("// vendor importer\n");
	}
	tmbi::PackageBuildOptions foreignOptions;
	foreignOptions.vendorCode = QStringLiteral("FREE");
	foreignOptions.sku = QStringLiteral("185");
	const auto foreignBuild =
		tmbi::buildDimPackage(reopenedDraft, content, QDir(temp.path()).filePath(QStringLiteral("foreign-support")),
			{}, foreignOptions);
	ok &= check(foreignBuild.ok, "build with foreign support metadata failed");
	ok &= check(!zipContains(foreignBuild.zipPath,
			QStringLiteral("Content/Runtime/Support/LOCAL_USER_Fixture.dsx")),
		"vendor LOCAL_USER support dsx entered the DIM zip");
	ok &= check(!zipContains(foreignBuild.zipPath,
			QStringLiteral("Content/Runtime/Support/LOCAL_USER_Fixture.dsa")),
		"vendor LOCAL_USER support dsa entered the DIM zip");
	ok &= check(zipContains(foreignBuild.zipPath,
			QStringLiteral("Content/Runtime/Support/") + foreignBuild.supportBaseName
				+ QStringLiteral(".dsx")),
		"generated support dsx missing from the DIM zip");

	// A non-directory object at dim_root proves a clean root cannot be created and must abort.
	const QString blockedOutput = QDir(temp.path()).filePath(QStringLiteral("blocked-stage"));
	QDir().mkpath(blockedOutput);
	const QString blockedRoot = QDir(blockedOutput).filePath(QStringLiteral("dim_root"));
	{
		QFile blocker(blockedRoot);
		ok &= check(blocker.open(QIODevice::WriteOnly), "blocked-stage fixture could not be created");
		blocker.write("not a directory\n");
	}
	const auto blockedBuild =
		tmbi::buildDimPackage(reopenedDraft, content, blockedOutput, {}, staleOptions);
	ok &= check(!blockedBuild.ok && blockedBuild.error.contains(blockedRoot),
		"writer did not abort with the unclean staging-root path");

	return ok ? 0 : 1;
}
