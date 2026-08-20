#include "ZipExtractor.h"

#include "miniz.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <limits>

namespace tmbi {

bool resolveZipEntryDestination(const QString& extractionRoot,
								const QString& entryName,
								QString* destination,
								QString* error)
{
	auto reject = [&](const QString& reason) {
		if (destination) {
			destination->clear();
		}
		if (error) {
			*error = reason;
		}
		return false;
	};

	QString entry = entryName;
	entry.replace(QLatin1Char('\\'), QLatin1Char('/'));
	if (entry.isEmpty()) {
		return reject(QStringLiteral("empty entry name"));
	}
	if (entry.startsWith(QLatin1Char('/')) || entry.startsWith(QStringLiteral("//"))) {
		return reject(QStringLiteral("absolute, UNC, or root-relative path"));
	}
	// A colon can introduce a drive path (C:) or NTFS alternate data stream.
	if (entry.contains(QLatin1Char(':'))) {
		return reject(QStringLiteral("drive-qualified, device, or alternate-stream path"));
	}

	const QStringList segments = entry.split(QLatin1Char('/'), Qt::KeepEmptyParts);
	for (const QString& segment : segments) {
		if (segment == QStringLiteral("..")) {
			return reject(QStringLiteral("parent traversal segment"));
		}
	}

	QString root = QDir::cleanPath(QFileInfo(extractionRoot).absoluteFilePath());
	root.replace(QLatin1Char('\\'), QLatin1Char('/'));
	const QString candidate = QDir::cleanPath(QDir(root).absoluteFilePath(entry));
	const QString rootPrefix = root.endsWith(QLatin1Char('/'))
		? root
		: root + QLatin1Char('/');
	if (!candidate.startsWith(rootPrefix, Qt::CaseInsensitive)) {
		return reject(QStringLiteral("normalized destination escapes extraction root"));
	}

	if (destination) {
		*destination = candidate;
	}
	if (error) {
		error->clear();
	}
	return true;
}

static QByteArray toZipPath(const QString& path)
{
	// miniz fopen APIs expect local 8-bit / UTF-8 on modern Windows builds.
	return QFile::encodeName(QDir::toNativeSeparators(path));
}

namespace {

struct ExtractWriteContext
{
	QFile* file = nullptr;
	quint64 maxBytes = 0;
	quint64 written = 0;
	QString error;
};

size_t boundedWrite(void* opaque, mz_uint64 fileOffset, const void* buffer, size_t size)
{
	auto* ctx = static_cast<ExtractWriteContext*>(opaque);
	if (!ctx || !ctx->file) {
		return 0;
	}
	if (fileOffset > ctx->maxBytes || size > ctx->maxBytes - fileOffset) {
		ctx->error = QStringLiteral("expanded data exceeded the declared per-file limit during extraction");
		return 0;
	}
	if (fileOffset > quint64(std::numeric_limits<qint64>::max())
		|| !ctx->file->seek(static_cast<qint64>(fileOffset))) {
		ctx->error = QStringLiteral("could not seek output file");
		return 0;
	}
	const qint64 wrote = ctx->file->write(static_cast<const char*>(buffer),
		static_cast<qint64>(size));
	if (wrote != static_cast<qint64>(size)) {
		ctx->error = QStringLiteral("short write while extracting output file");
		return 0;
	}
	ctx->written = qMax(ctx->written, quint64(fileOffset) + quint64(size));
	return size;
}

QString formatBytes(quint64 bytes)
{
	return QStringLiteral("%1 bytes").arg(bytes);
}

} // namespace

ZipExtractResult extractZipArchive(const QString& zipPath,
									  const QString& destDir,
									  const ZipExtractLimits& limits)
{
	ZipExtractResult result;

	QFileInfo zipInfo(zipPath);
	if (!zipInfo.exists() || !zipInfo.isFile()) {
		result.error = QStringLiteral("Zip not found: %1").arg(zipPath);
		return result;
	}

	QDir destination(destDir);
	const bool destinationExisted = destination.exists();
	if (destinationExisted
		&& !destination.entryList(QDir::AllEntries | QDir::NoDotAndDotDot).isEmpty()) {
		result.error = QStringLiteral("Extraction destination is not empty: %1").arg(destDir);
		return result;
	}
	if (!destinationExisted && !QDir().mkpath(destDir)) {
		result.error = QStringLiteral("Could not create extraction destination: %1").arg(destDir);
		return result;
	}

	auto cleanupPartial = [&]() {
		QDir partial(destDir);
		if (partial.exists()) {
			partial.removeRecursively();
		}
		if (destinationExisted) {
			QDir().mkpath(destDir);
		}
	};

	mz_zip_archive zip;
	mz_zip_zero_struct(&zip);

	const QByteArray zipUtf8 = toZipPath(zipPath);
	if (!mz_zip_reader_init_file(&zip, zipUtf8.constData(), 0)) {
		result.error = QStringLiteral("Failed to open zip (%1): %2")
						   .arg(QString::fromUtf8(mz_zip_get_error_string(mz_zip_get_last_error(&zip))))
						   .arg(zipPath);
		return result;
	}

	const mz_uint num = mz_zip_reader_get_num_files(&zip);
	if (quint64(num) > limits.maxEntries) {
		mz_zip_reader_end(&zip);
		cleanupPartial();
		result.error = QStringLiteral("Zip entry-count limit exceeded: %1 entries (limit %2)")
			.arg(num).arg(limits.maxEntries);
		return result;
	}

	quint64 totalExpanded = 0;
	for (mz_uint i = 0; i < num; ++i) {
		mz_zip_archive_file_stat st;
		if (!mz_zip_reader_file_stat(&zip, i, &st)) {
			mz_zip_reader_end(&zip);
			cleanupPartial();
			result.error = QStringLiteral("Could not inspect zip entry %1").arg(i);
			return result;
		}
		if (mz_zip_reader_is_file_a_directory(&zip, i)) {
			continue;
		}
		const quint64 expanded = quint64(st.m_uncomp_size);
		const quint64 compressed = quint64(st.m_comp_size);
		if (expanded > limits.maxFileExpandedBytes) {
			mz_zip_reader_end(&zip);
			cleanupPartial();
			result.error = QStringLiteral("Zip per-file expanded-size limit exceeded by entry %1: %2 (limit %3)")
				.arg(QString::fromUtf8(st.m_filename), formatBytes(expanded),
					 formatBytes(limits.maxFileExpandedBytes));
			return result;
		}
		if (expanded > limits.maxTotalExpandedBytes - qMin(totalExpanded, limits.maxTotalExpandedBytes)) {
			mz_zip_reader_end(&zip);
			cleanupPartial();
			result.error = QStringLiteral("Zip total expanded-size limit exceeded at entry %1 (limit %2)")
				.arg(QString::fromUtf8(st.m_filename), formatBytes(limits.maxTotalExpandedBytes));
			return result;
		}
		totalExpanded += expanded;
		if (expanded >= limits.ratioCheckMinExpandedBytes && limits.maxExpansionRatio > 0.0) {
			const double ratio = compressed == 0
				? std::numeric_limits<double>::infinity()
				: double(expanded) / double(compressed);
			if (ratio > limits.maxExpansionRatio) {
				mz_zip_reader_end(&zip);
				cleanupPartial();
				result.error = QStringLiteral("Zip expansion-ratio limit exceeded by entry %1: %2x (limit %3x)")
					.arg(QString::fromUtf8(st.m_filename))
					.arg(ratio, 0, 'f', 1)
					.arg(limits.maxExpansionRatio, 0, 'f', 1);
				return result;
			}
		}
	}

	for (mz_uint i = 0; i < num; ++i) {
		mz_zip_archive_file_stat st;
		if (!mz_zip_reader_file_stat(&zip, i, &st)) {
			mz_zip_reader_end(&zip);
			cleanupPartial();
			result.error = QStringLiteral("Could not re-read zip entry %1 during extraction").arg(i);
			return result;
		}
		if (mz_zip_reader_is_file_a_directory(&zip, i)) {
			continue;
		}

		const QString entry = QString::fromUtf8(st.m_filename);
		QString outPath;
		QString pathError;
		if (!resolveZipEntryDestination(destDir, entry, &outPath, &pathError)) {
			mz_zip_reader_end(&zip);
			cleanupPartial();
			result.error = QStringLiteral("Unsafe zip entry \"%1\": %2").arg(entry, pathError);
			return result;
		}
		// Some writers store directory markers as zero-byte entries with a trailing slash.
		if (entry.endsWith(QLatin1Char('/')) || entry.endsWith(QLatin1Char('\\'))) {
			if (!QDir().mkpath(outPath)) {
				mz_zip_reader_end(&zip);
				cleanupPartial();
				result.error = QStringLiteral("Could not create zip directory entry: %1").arg(entry);
				return result;
			}
			continue;
		}

		if (!QDir().mkpath(QFileInfo(outPath).absolutePath())) {
			mz_zip_reader_end(&zip);
			cleanupPartial();
			result.error = QStringLiteral("Could not create parent directory for zip entry: %1").arg(entry);
			return result;
		}
		if (QFileInfo::exists(outPath)) {
			mz_zip_reader_end(&zip);
			cleanupPartial();
			result.error = QStringLiteral("Zip entry would overwrite an existing path: %1").arg(entry);
			return result;
		}

		QFile outFile(outPath);
		if (!outFile.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
			mz_zip_reader_end(&zip);
			cleanupPartial();
			result.error = QStringLiteral("Could not create output for zip entry %1: %2")
				.arg(entry, outFile.errorString());
			return result;
		}
		ExtractWriteContext writeContext;
		writeContext.file = &outFile;
		writeContext.maxBytes = qMin<quint64>(quint64(st.m_uncomp_size), limits.maxFileExpandedBytes);
		if (!mz_zip_reader_extract_to_callback(&zip, i, boundedWrite, &writeContext, 0)) {
			const QString zipErr =
				QString::fromUtf8(mz_zip_get_error_string(mz_zip_get_last_error(&zip)));
			outFile.close();
			mz_zip_reader_end(&zip);
			cleanupPartial();
			result.error = QStringLiteral("Failed extracting \"%1\": %2%3")
				.arg(entry, zipErr,
					 writeContext.error.isEmpty() ? QString() : QStringLiteral("; %1").arg(writeContext.error));
			return result;
		}
		outFile.close();
		if (writeContext.written != quint64(st.m_uncomp_size)) {
			mz_zip_reader_end(&zip);
			cleanupPartial();
			result.error = QStringLiteral("Expanded size mismatch for zip entry %1: wrote %2, expected %3")
				.arg(entry).arg(writeContext.written).arg(quint64(st.m_uncomp_size));
			return result;
		}
		++result.fileCount;
	}

	mz_zip_reader_end(&zip);
	result.ok = true;
	return result;
}

} // namespace tmbi
