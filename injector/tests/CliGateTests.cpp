#include <QCoreApplication>
#include <QFileInfo>
#include <QProcess>
#include <QTemporaryDir>

#include <miniz.h>

#include <iostream>

namespace {
bool check(bool condition, const char* message)
{
	if (!condition) std::cerr << message << '\n';
	return condition;
}

bool writeZip(const QString& path, const QByteArray& duf, const QList<QByteArray>& meshEntries = {})
{
	mz_zip_archive zip{};
	const QByteArray native = QFileInfo(path).absoluteFilePath().toLocal8Bit();
	if (!mz_zip_writer_init_file(&zip, native.constData(), 0)) return false;
	const char* name = "Content/Props/TMBI/Fixture.duf";
	bool added = mz_zip_writer_add_mem(&zip, name, duf.constData(), duf.size(),
		MZ_BEST_COMPRESSION) != 0;
	// The Scene ID gate only fires on package-internal .dsf references, so every
	// referenced mesh must ship in this package's Content root.
	for (const QByteArray& mesh : meshEntries) {
		const int eq = mesh.indexOf('=');
		if (eq <= 0) continue;
		const QByteArray entryName = "Content/" + mesh.left(eq);
		const QByteArray entryData = mesh.mid(eq + 1);
		added = added && mz_zip_writer_add_mem(&zip, entryName.constData(),
			entryData.constData(), entryData.size(), MZ_BEST_COMPRESSION) != 0;
	}
	const bool finalized = added && mz_zip_writer_finalize_archive(&zip) != 0;
	mz_zip_writer_end(&zip);
	return finalized;
}

int runCli(const QString& zip, QByteArray* out, QByteArray* err)
{
	QProcess process;
	process.setProgram(QString::fromLocal8Bit(TMBI_APP_PATH));
	process.setArguments({QStringLiteral("--ingest-zip"), zip,
		QStringLiteral("--vendor"), QStringLiteral("FREE"),
		QStringLiteral("--sku"), QStringLiteral("162"),
		QStringLiteral("--product-name"), QStringLiteral("CLI Gate Fixture")});
	process.start();
	if (!process.waitForStarted(10000) || !process.waitForFinished(60000)) return -999;
	*out = process.readAllStandardOutput();
	*err = process.readAllStandardError();
	return process.exitCode();
}
}

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	QTemporaryDir temp;
	bool ok = check(temp.isValid(), "temporary directory unavailable");
	const QByteArray single = R"JSON({
 "asset_info":{"type":"scene_subset","contributor":{"author":"Fixture"}},
 "scene":{"nodes":[{"id":"Main","name":"Main","label":"Main",
 "url":"/data/V/CLI/Main.dsf#Main"}]}
})JSON";
	const QByteArray ambiguous = R"JSON({
 "asset_info":{"type":"scene_subset","contributor":{"author":"Fixture"}},
 "scene":{"nodes":[
  {"id":"One","name":"One","label":"One","url":"/data/V/CLI/One.dsf#One"},
  {"id":"Two","name":"Two","label":"Two","url":"/data/V/CLI/Two.dsf#Two"}
 ]}
})JSON";
	const QString singleZip = temp.filePath(QStringLiteral("single.zip"));
	const QString ambiguousZip = temp.filePath(QStringLiteral("ambiguous.zip"));
	ok &= check(writeZip(singleZip, single,
		{QByteArrayLiteral("data/V/CLI/Main.dsf=")}), "single fixture zip failed");
	ok &= check(writeZip(ambiguousZip, ambiguous,
		{QByteArrayLiteral("data/V/CLI/One.dsf="),
		 QByteArrayLiteral("data/V/CLI/Two.dsf=")}), "ambiguous fixture zip failed");

	QByteArray out, err;
	const int safeExit = runCli(singleZip, &out, &err);
	ok &= check(safeExit == 0, "safe single-root CLI did not exit 0");
	ok &= check(out.contains("context_mappings=auto_confirmed_unambiguous"),
		"safe CLI did not report auto-confirmation");

	out.clear(); err.clear();
	const int reviewExit = runCli(ambiguousZip, &out, &err);
	if (reviewExit != 2) {
		std::cerr << "ambiguous exit=" << reviewExit << "\nstdout:\n"
			<< out.constData() << "\nstderr:\n" << err.constData() << '\n';
	}
	ok &= check(reviewExit == 2, "ambiguous CLI did not exit 2");
	ok &= check(err.contains("review_required"), "ambiguous CLI omitted review_required report");
	ok &= check(!out.contains("support_dsx="), "ambiguous CLI reached packaging output");
	return ok ? 0 : 1;
}
