#include "ZipExtractor.h"

#include "miniz.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <iostream>

namespace {

struct TestEntry
{
	QString name;
	QByteArray data;
};

bool createZip(const QString& path, const QVector<TestEntry>& entries)
{
	mz_zip_archive zip;
	mz_zip_zero_struct(&zip);
	const QByteArray nativePath = QFile::encodeName(QDir::toNativeSeparators(path));
	if (!mz_zip_writer_init_file(&zip, nativePath.constData(), 0)) {
		return false;
	}
	for (const TestEntry& entry : entries) {
		const QByteArray name = entry.name.toUtf8();
		if (!mz_zip_writer_add_mem(&zip, name.constData(), entry.data.constData(),
				size_t(entry.data.size()), MZ_BEST_COMPRESSION)) {
			mz_zip_writer_end(&zip);
			return false;
		}
	}
	const bool finalized = mz_zip_writer_finalize_archive(&zip) != 0;
	mz_zip_writer_end(&zip);
	return finalized;
}

bool destinationClean(const QString& path)
{
	QDir dir(path);
	return !dir.exists() || dir.entryList(QDir::AllEntries | QDir::NoDotAndDotDot).isEmpty();
}

bool expectLimitRejected(const QString& zipPath,
						 const QString& destPath,
						 const tmbi::ZipExtractLimits& limits,
						 const QString& errorNeedle)
{
	const tmbi::ZipExtractResult result = tmbi::extractZipArchive(zipPath, destPath, limits);
	if (result.ok || !result.error.contains(errorNeedle, Qt::CaseInsensitive)) {
		std::cerr << "Expected limit rejection containing '" << errorNeedle.toStdString()
				  << "', got: " << result.error.toStdString() << "\n";
		return false;
	}
	if (!destinationClean(destPath)) {
		std::cerr << "Rejected extraction left partial output: " << destPath.toStdString() << "\n";
		return false;
	}
	return true;
}

bool expectAccepted(const QString& root, const QString& entry, const QString& suffix)
{
	QString destination;
	QString error;
	if (!tmbi::resolveZipEntryDestination(root, entry, &destination, &error)) {
		std::cerr << "Expected accepted path: " << entry.toStdString()
				  << " (" << error.toStdString() << ")\n";
		return false;
	}
	QString normalizedDestination = destination;
	normalizedDestination.replace(QLatin1Char('\\'), QLatin1Char('/'));
	QString normalizedSuffix = suffix;
	normalizedSuffix.replace(QLatin1Char('\\'), QLatin1Char('/'));
	if (!normalizedDestination.endsWith(normalizedSuffix, Qt::CaseInsensitive)) {
		std::cerr << "Unexpected destination: " << destination.toStdString() << "\n";
		return false;
	}
	return true;
}

bool expectRejected(const QString& root, const QString& entry)
{
	QString destination = QStringLiteral("sentinel");
	QString error;
	if (tmbi::resolveZipEntryDestination(root, entry, &destination, &error)) {
		std::cerr << "Expected rejected path: " << entry.toStdString() << "\n";
		return false;
	}
	if (!destination.isEmpty() || error.isEmpty()) {
		std::cerr << "Rejected path did not return a clear error: " << entry.toStdString() << "\n";
		return false;
	}
	return true;
}

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	QTemporaryDir root;
	if (!root.isValid()) {
		std::cerr << "Could not create temporary extraction root\n";
		return 1;
	}

	bool ok = true;
	ok &= expectAccepted(root.path(), QStringLiteral("Content/People/item.duf"),
					 QStringLiteral("Content/People/item.duf"));
	ok &= expectAccepted(root.path(), QStringLiteral("Content\\Runtime\\item.dsf"),
					 QStringLiteral("Content/Runtime/item.dsf"));
	ok &= expectAccepted(root.path(), QStringLiteral("folder/filename..duf"),
					 QStringLiteral("folder/filename..duf"));

	const QStringList rejected = {
		QString(),
		QStringLiteral("../escape.duf"),
		QStringLiteral("Content/../../escape.duf"),
		QStringLiteral("Content\\..\\escape.duf"),
		QStringLiteral("C:/escape.duf"),
		QStringLiteral("C:\\escape.duf"),
		QStringLiteral("/escape.duf"),
		QStringLiteral("\\escape.duf"),
		QStringLiteral("//server/share/escape.duf"),
		QStringLiteral("\\\\server\\share\\escape.duf"),
		QStringLiteral("\\\\?\\C:\\escape.duf"),
		QStringLiteral("\\\\.\\C:\\escape.duf"),
		QStringLiteral("Content/file.duf:stream")
	};
	for (const QString& entry : rejected) {
		ok &= expectRejected(root.path(), entry);
	}

	// TMBI-140: limits are injectable so boundaries are exercised without huge fixtures.
	const QString boundaryZip = root.filePath(QStringLiteral("boundary.zip"));
	ok &= createZip(boundaryZip,
		{{QStringLiteral("Content/a.duf"), QByteArray(64, 'a')},
		 {QStringLiteral("Content/b.dsf"), QByteArray(64, 'b')}});
	tmbi::ZipExtractLimits boundaryLimits;
	boundaryLimits.maxEntries = 2;
	boundaryLimits.maxFileExpandedBytes = 64;
	boundaryLimits.maxTotalExpandedBytes = 128;
	boundaryLimits.maxExpansionRatio = 0.0;
	const QString boundaryDest = root.filePath(QStringLiteral("boundary-out"));
	const tmbi::ZipExtractResult boundary =
		tmbi::extractZipArchive(boundaryZip, boundaryDest, boundaryLimits);
	if (!boundary.ok || boundary.fileCount != 2
		|| QFileInfo(root.filePath(QStringLiteral("boundary-out/Content/a.duf"))).size() != 64) {
		std::cerr << "Expected exact-limit archive to extract: "
				  << boundary.error.toStdString() << "\n";
		ok = false;
	}

	const QString countZip = root.filePath(QStringLiteral("count.zip"));
	ok &= createZip(countZip,
		{{QStringLiteral("a"), QByteArray("1")}, {QStringLiteral("b"), QByteArray("2")},
		 {QStringLiteral("c"), QByteArray("3")}});
	tmbi::ZipExtractLimits countLimits = boundaryLimits;
	countLimits.maxEntries = 2;
	ok &= expectLimitRejected(countZip, root.filePath(QStringLiteral("count-out")),
		countLimits, QStringLiteral("entry-count limit"));

	const QString fileZip = root.filePath(QStringLiteral("file-size.zip"));
	ok &= createZip(fileZip, {{QStringLiteral("large.duf"), QByteArray(65, 'x')}});
	tmbi::ZipExtractLimits fileLimits = boundaryLimits;
	fileLimits.maxEntries = 10;
	ok &= expectLimitRejected(fileZip, root.filePath(QStringLiteral("file-size-out")),
		fileLimits, QStringLiteral("per-file expanded-size limit"));

	const QString totalZip = root.filePath(QStringLiteral("total-size.zip"));
	ok &= createZip(totalZip,
		{{QStringLiteral("a.duf"), QByteArray(40, 'a')},
		 {QStringLiteral("b.dsf"), QByteArray(40, 'b')}});
	tmbi::ZipExtractLimits totalLimits = boundaryLimits;
	totalLimits.maxEntries = 10;
	totalLimits.maxFileExpandedBytes = 64;
	totalLimits.maxTotalExpandedBytes = 79;
	ok &= expectLimitRejected(totalZip, root.filePath(QStringLiteral("total-size-out")),
		totalLimits, QStringLiteral("total expanded-size limit"));

	const QString ratioZip = root.filePath(QStringLiteral("ratio.zip"));
	ok &= createZip(ratioZip,
		{{QStringLiteral("bomb.dsf"), QByteArray(4096, '\0')}});
	tmbi::ZipExtractLimits ratioLimits;
	ratioLimits.maxEntries = 10;
	ratioLimits.maxFileExpandedBytes = 5000;
	ratioLimits.maxTotalExpandedBytes = 5000;
	ratioLimits.maxExpansionRatio = 2.0;
	ratioLimits.ratioCheckMinExpandedBytes = 1;
	ok &= expectLimitRejected(ratioZip, root.filePath(QStringLiteral("ratio-out")),
		ratioLimits, QStringLiteral("expansion-ratio limit"));

	return ok ? 0 : 1;
}
