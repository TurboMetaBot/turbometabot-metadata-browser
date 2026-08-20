#pragma once

#include <QString>
#include <QtGlobal>

namespace tmbi {

struct ZipExtractResult
{
	bool ok = false;
	QString error;
	int fileCount = 0;
};

/** TMBI-140 defaults; callers/tests may supply tighter limits. */
struct ZipExtractLimits
{
	quint64 maxEntries = 250000;
	quint64 maxFileExpandedBytes = 8ULL * 1024 * 1024 * 1024;
	quint64 maxTotalExpandedBytes = 64ULL * 1024 * 1024 * 1024;
	double maxExpansionRatio = 1000.0;
	quint64 ratioCheckMinExpandedBytes = 64ULL * 1024 * 1024;
};

/**
	Extract a zip archive into destDir (created if needed).
	Uses vendored miniz. Paths inside the archive may use / or \\.
*/
ZipExtractResult extractZipArchive(const QString& zipPath,
									  const QString& destDir,
									  const ZipExtractLimits& limits = ZipExtractLimits{});

/**
	Resolve an archive entry beneath extractionRoot. Returns false for absolute,
	device, drive-qualified, traversal, or otherwise escaping paths.
	Exposed so containment policy can be regression-tested without writing files.
*/
bool resolveZipEntryDestination(const QString& extractionRoot,
								const QString& entryName,
								QString* destination,
								QString* error = nullptr);

} // namespace tmbi
