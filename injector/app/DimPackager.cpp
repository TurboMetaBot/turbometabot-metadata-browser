#include "DimPackager.h"

#include "miniz.h"
#include "miniz_tdef.h"

#include <QDir>
#include <QDirIterator>
#include <QDomDocument>
#include <QDomElement>
#include <QFile>
#include <QFileInfo>

namespace tmbi {
namespace {

QString sanitizeIdentityPart(QString s)
{
	s = s.trimmed();
	for (QChar& ch : s) {
		if (ch.isLetterOrNumber() || ch == QLatin1Char('_') || ch == QLatin1Char('-')) {
			continue;
		}
		ch = QLatin1Char('_');
	}
	while (s.contains(QStringLiteral("__"))) {
		s.replace(QStringLiteral("__"), QStringLiteral("_"));
	}
	return s;
}

QString supportBaseName(const MetadataModel& draft)
{
	const QString store = draft.storeId().isEmpty() ? QStringLiteral("ThirdParty") : draft.storeId();
	const QString token =
		draft.productToken().isEmpty() ? QStringLiteral("0000") : draft.productToken();
	const QString name = sanitizeIdentityPart(draft.productName());
	// CDDS Support stems uppercase the store segment (DAZ_3D_…).
	return sanitizeIdentityPart(store).toUpper() + QLatin1Char('_') + sanitizeIdentityPart(token)
		   + QLatin1Char('_') + name;
}

QDomElement elemWithValue(QDomDocument& doc, const QString& tag, const QString& value)
{
	QDomElement el = doc.createElement(tag);
	el.setAttribute(QStringLiteral("VALUE"), value);
	return el;
}

bool writeTextFile(const QString& path, const QString& text, QString* errorOut)
{
	QDir().mkpath(QFileInfo(path).absolutePath());
	QFile f(path);
	if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		if (errorOut) {
			*errorOut = QStringLiteral("Cannot write %1").arg(path);
		}
		return false;
	}
	f.write(text.toUtf8());
	return true;
}

/**
	CDDS SupportAssets list non-Asset payload files (thumbnails, textures, data/*.dsf),
	not the browsable .duf Assets themselves. Walk Content and exclude primary assets /
	Support writers / Thumbs.db.
*/
QStringList collectSupportAssetPaths(const QString& contentRoot)
{
	QStringList paths;
	if (contentRoot.isEmpty() || !QDir(contentRoot).exists()) {
		return paths;
	}
	QDirIterator it(contentRoot, QDir::Files, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		it.next();
		QString rel = QDir(contentRoot).relativeFilePath(it.filePath());
		rel.replace(QLatin1Char('\\'), QLatin1Char('/'));
		const QString lower = rel.toLower();
		if (lower.startsWith(QStringLiteral("runtime/support/"))) {
			continue;
		}
		const QFileInfo fi(it.filePath());
		const QString suffix = fi.suffix().toLower();
		if (suffix == QLatin1String("duf") || suffix == QLatin1String("dsa")
			|| suffix == QLatin1String("dsx")) {
			continue;
		}
		if (fi.fileName().compare(QStringLiteral("Thumbs.db"), Qt::CaseInsensitive) == 0) {
			continue;
		}
		paths.append(rel);
	}
	paths.sort(Qt::CaseInsensitive);
	return paths;
}

/** Vendor zips often ship LOCAL_USER Support metadata; remove before writing ours. */
bool purgeForeignSupportMetadata(const QString& contentDest, QString* errorOut)
{
	const QString supportDir = QDir(contentDest).filePath(QStringLiteral("Runtime/Support"));
	QDir dir(supportDir);
	if (!dir.exists()) {
		return true;
	}
	const QFileInfoList entries = dir.entryInfoList(QDir::Files);
	for (const QFileInfo& fi : entries) {
		const QString suffix = fi.suffix().toLower();
		if (suffix != QLatin1String("dsx") && suffix != QLatin1String("dsa")
			&& suffix != QLatin1String("jpg") && suffix != QLatin1String("jpeg")) {
			continue;
		}
		if (!QFile::remove(fi.absoluteFilePath())) {
			if (errorOut) {
				*errorOut = QStringLiteral("Could not remove foreign support metadata: %1")
								.arg(fi.absoluteFilePath());
			}
			return false;
		}
	}
	return true;
}

QString writeSupportDsx(MetadataModel* draft,
						const QString& supportDsxRel,
						const QString& contentRoot,
						QString* errorOut)
{
	QDomDocument doc;
	doc.appendChild(doc.createProcessingInstruction(
		QStringLiteral("xml"), QStringLiteral("version=\"1.0\" encoding=\"UTF-8\"")));

	QDomElement root = doc.createElement(QStringLiteral("ContentDBInstall"));
	root.setAttribute(QStringLiteral("VERSION"), QStringLiteral("1.0"));
	doc.appendChild(root);

	QDomElement products = doc.createElement(QStringLiteral("Products"));
	root.appendChild(products);

	QDomElement product = elemWithValue(doc, QStringLiteral("Product"), draft->productName());
	products.appendChild(product);

	if (!draft->storeId().isEmpty()) {
		product.appendChild(elemWithValue(doc, QStringLiteral("StoreID"), draft->storeId()));
	}
	product.appendChild(elemWithValue(doc, QStringLiteral("GlobalID"), draft->globalId()));
	product.appendChild(elemWithValue(doc, QStringLiteral("ProductToken"), draft->productToken()));

	QDomElement artists = doc.createElement(QStringLiteral("Artists"));
	const QStringList artistList =
		draft->artists().isEmpty() ? QStringList{QStringLiteral("Unknown")} : draft->artists();
	for (const QString& a : artistList) {
		artists.appendChild(elemWithValue(doc, QStringLiteral("Artist"), a));
	}
	product.appendChild(artists);

	QDomElement assets = doc.createElement(QStringLiteral("Assets"));
	for (const AssetDraft& a : draft->assets()) {
		if (a.excludeFromAssets) {
			continue;
		}
		QDomElement asset = elemWithValue(doc, QStringLiteral("Asset"), a.relativePath);
		asset.appendChild(elemWithValue(
			doc,
			QStringLiteral("ContentType"),
			a.contentType.isEmpty() ? QStringLiteral("Preset") : a.contentType));
		asset.appendChild(elemWithValue(doc, QStringLiteral("Audience"), QStringLiteral("Teens")));

		QString categoryError;
		if (!a.categories.isEmpty() && !validateCategoryPaths(a.categories, &categoryError)) {
			if (errorOut) *errorOut = categoryError;
			return {};
		}
		QDomElement cats = doc.createElement(QStringLiteral("Categories"));
		QStringList categories = a.categories;
		if (categories.isEmpty()) {
			categories.append(QStringLiteral("/Default"));
		}
		for (const QString& c : categories) {
			cats.appendChild(elemWithValue(doc, QStringLiteral("Category"), c));
		}
		asset.appendChild(cats);

		if (!a.compatibilities.isEmpty()) {
			QDomElement comps = doc.createElement(QStringLiteral("Compatibilities"));
			for (const QString& c : a.compatibilities) {
				comps.appendChild(elemWithValue(doc, QStringLiteral("Compatibility"), c));
			}
			asset.appendChild(comps);
		}
		if (!a.compatibilityBase.isEmpty()) {
			asset.appendChild(
				elemWithValue(doc, QStringLiteral("CompatibilityBase"), a.compatibilityBase));
		}
		QDomElement userwords = doc.createElement(QStringLiteral("Userwords"));
		userwords.appendChild(elemWithValue(doc, QStringLiteral("Userword"), QString()));
		asset.appendChild(userwords);

		assets.appendChild(asset);
	}
	product.appendChild(assets);

	QDomElement supportAssets =
		elemWithValue(doc, QStringLiteral("SupportAssets"), QStringLiteral("/") + supportDsxRel);
	const QStringList supportPaths = collectSupportAssetPaths(contentRoot);
	for (const QString& rel : supportPaths) {
		supportAssets.appendChild(
			elemWithValue(doc, QStringLiteral("SupportAsset"), QStringLiteral("/") + rel));
	}
	product.appendChild(supportAssets);

	if (!draft->objectCompatibilities().isEmpty()) {
		QDomElement ocs = doc.createElement(QStringLiteral("ObjectCompatibilities"));
		for (const ObjectCompatibilityDraft& o : draft->objectCompatibilities()) {
			QDomElement oc = doc.createElement(QStringLiteral("ObjectCompatibility"));
			oc.setAttribute(QStringLiteral("VALUE"), o.value);
			oc.setAttribute(QStringLiteral("REF"), o.ref);
			ocs.appendChild(oc);
		}
		product.appendChild(ocs);
	}

	return doc.toString(2);
}

QString supportDsaScript()
{
	return QStringLiteral(
		"// DAZ Studio version 4.6.0.18 filetype DAZ Script\n"
		"if( App.version >= 67109158 ) {\n"
		"   var oFile = new DzFile( getScriptFileName() );\n"
		"   var oAssetMgr = App.getAssetMgr();\n"
		"   if( oAssetMgr ) {\n"
		"      oAssetMgr.queueDBMetaFile( oFile.baseName() );\n"
		"   }\n"
		"}\n");
}

QString writeSupplement(const MetadataModel& draft)
{
	QDomDocument doc;
	QDomElement root = doc.createElement(QStringLiteral("ProductSupplement"));
	root.setAttribute(QStringLiteral("VERSION"), QStringLiteral("0.1"));
	doc.appendChild(root);
	root.appendChild(elemWithValue(doc, QStringLiteral("ProductName"), draft.productName()));
	root.appendChild(elemWithValue(doc, QStringLiteral("InstallTypes"), QStringLiteral("Content")));
	root.appendChild(
		elemWithValue(doc, QStringLiteral("ProductTags"), QStringLiteral("DAZStudio4_5")));
	return doc.toString(2);
}

bool copyDirectoryRecursive(const QString& src, const QString& dst, QString* errorOut)
{
	QDir srcDir(src);
	if (!srcDir.exists()) {
		if (errorOut) {
			*errorOut = QStringLiteral("Source missing: %1").arg(src);
		}
		return false;
	}
	QDir().mkpath(dst);
	const QFileInfoList entries =
		srcDir.entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot);
	for (const QFileInfo& fi : entries) {
		const QString destPath = QDir(dst).filePath(fi.fileName());
		if (fi.isDir()) {
			if (!copyDirectoryRecursive(fi.absoluteFilePath(), destPath, errorOut)) {
				return false;
			}
		} else {
			QDir().mkpath(QFileInfo(destPath).absolutePath());
			if (QFile::exists(destPath)) {
				QFile::remove(destPath);
			}
			if (!QFile::copy(fi.absoluteFilePath(), destPath)) {
				if (errorOut) {
					*errorOut = QStringLiteral("Copy failed: %1 → %2")
									.arg(fi.absoluteFilePath(), destPath);
				}
				return false;
			}
		}
	}
	return true;
}

QStringList listFilesRelative(const QString& root)
{
	QStringList out;
	QDirIterator it(root, QDir::Files, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		it.next();
		QString rel = QDir(root).relativeFilePath(it.filePath());
		rel.replace(QLatin1Char('\\'), QLatin1Char('/'));
		out.append(rel);
	}
	out.sort(Qt::CaseInsensitive);
	return out;
}

QString writeManifest(const QString& globalId, const QStringList& contentRelativeFiles)
{
	QDomDocument doc;
	QDomElement root = doc.createElement(QStringLiteral("DAZInstallManifest"));
	root.setAttribute(QStringLiteral("VERSION"), QStringLiteral("0.1"));
	doc.appendChild(root);
	root.appendChild(elemWithValue(doc, QStringLiteral("GlobalID"), globalId));
	for (const QString& rel : contentRelativeFiles) {
		QDomElement file = doc.createElement(QStringLiteral("File"));
		file.setAttribute(QStringLiteral("TARGET"), QStringLiteral("Content"));
		file.setAttribute(QStringLiteral("ACTION"), QStringLiteral("Install"));
		file.setAttribute(QStringLiteral("VALUE"), QStringLiteral("Content/") + rel);
		root.appendChild(file);
	}
	return doc.toString(2);
}

bool zipDirectoryContents(const QString& packageRoot, const QString& zipPath, QString* errorOut)
{
	if (QFile::exists(zipPath)) {
		QFile::remove(zipPath);
	}
	QDir().mkpath(QFileInfo(zipPath).absolutePath());

	mz_zip_archive zip;
	mz_zip_zero_struct(&zip);
	const QByteArray zipUtf8 = QFile::encodeName(QDir::toNativeSeparators(zipPath));
	if (!mz_zip_writer_init_file(&zip, zipUtf8.constData(), 0)) {
		if (errorOut) {
			*errorOut = QStringLiteral("Failed to create zip: %1").arg(zipPath);
		}
		return false;
	}

	// DIM rejects miniz defaults: data-descriptor bit (0x8) + UTF-8 bit (0x800).
	// Match Install Manager–friendly archives (7-Zip / stock DIM): sizes in local
	// headers, general-purpose flags clear. Do not OR with MZ_DEFAULT_COMPRESSION
	// (-1) — that clears the high flags via miniz's negative-level reset.
	//
	// Important: mz_zip_writer_add_mem() ignores MZ_ZIP_FLAG_WRITE_HEADER_SET_SIZE
	// and always emits data descriptors. Use add_read_buf_callback (same path as
	// add_file) so WRITE_HEADER_SET_SIZE is honored, while QFile covers long paths.
	const mz_uint levelAndFlags = static_cast<mz_uint>(MZ_DEFAULT_LEVEL)
								  | MZ_ZIP_FLAG_WRITE_HEADER_SET_SIZE
								  | MZ_ZIP_FLAG_ASCII_FILENAME;

	auto openLongPath = [](QFile* f, const QString& path) -> bool {
		f->setFileName(path);
		if (f->open(QIODevice::ReadOnly)) {
			return true;
		}
#ifdef Q_OS_WIN
		// CRT fopen used by miniz hits MAX_PATH (~260). Qt + \\?\ opens long paths.
		QString native = QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath());
		if (!native.startsWith(QStringLiteral("\\\\?\\"))) {
			if (native.startsWith(QStringLiteral("\\\\"))) {
				native = QStringLiteral("\\\\?\\UNC\\") + native.mid(2);
			} else {
				native = QStringLiteral("\\\\?\\") + native;
			}
		}
		f->setFileName(native);
		return f->open(QIODevice::ReadOnly);
#else
		return false;
#endif
	};

	struct ZipReadState {
		QFile* file = nullptr;
	};
	auto zipReadCb = [](void* opaque, mz_uint64 file_ofs, void* buf, size_t n) -> size_t {
		auto* st = static_cast<ZipReadState*>(opaque);
		if (!st || !st->file) {
			return 0;
		}
		if (!st->file->seek(static_cast<qint64>(file_ofs))) {
			return 0;
		}
		const qint64 got = st->file->read(static_cast<char*>(buf), static_cast<qint64>(n));
		return got > 0 ? static_cast<size_t>(got) : 0;
	};

	QDirIterator it(packageRoot, QDir::Files, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		it.next();
		QString rel = QDir(packageRoot).relativeFilePath(it.filePath());
		rel.replace(QLatin1Char('\\'), QLatin1Char('/'));
		const QByteArray archName = rel.toUtf8();

		QFile in;
		if (!openLongPath(&in, it.filePath())) {
			mz_zip_writer_end(&zip);
			if (errorOut) {
				*errorOut = QStringLiteral("Failed reading %1 for zip (path length %2)")
								.arg(rel)
								.arg(it.filePath().size());
			}
			return false;
		}
		ZipReadState st;
		st.file = &in;
		const mz_uint64 fileSize = static_cast<mz_uint64>(qMax<qint64>(0, in.size()));
		if (!mz_zip_writer_add_read_buf_callback(&zip,
												 archName.constData(),
												 zipReadCb,
												 &st,
												 fileSize,
												 nullptr,
												 nullptr,
												 0,
												 levelAndFlags,
												 nullptr,
												 0,
												 nullptr,
												 0)) {
			mz_zip_writer_end(&zip);
			if (errorOut) {
				*errorOut = QStringLiteral("Failed adding %1 to zip").arg(rel);
			}
			return false;
		}
		in.close();
	}

	if (!mz_zip_writer_finalize_archive(&zip)) {
		mz_zip_writer_end(&zip);
		if (errorOut) {
			*errorOut = QStringLiteral("Failed finalizing zip");
		}
		return false;
	}
	mz_zip_writer_end(&zip);
	return true;
}

void ensureProductIdentity(MetadataModel* draft)
{
	ensureGlobalId(draft);
	if (draft->productToken().isEmpty()) {
		// Last-resort placeholder when intake SKU was never set (TMBI-7: prefer Generate / intake).
		draft->setProductToken(draft->globalId().left(8));
	}
	if (draft->artists().isEmpty()) {
		draft->setArtists({QStringLiteral("Unknown")});
	}
}

bool isGzipMagic(const QByteArray& data)
{
	return data.size() >= 2 && static_cast<unsigned char>(data.at(0)) == 0x1f
		   && static_cast<unsigned char>(data.at(1)) == 0x8b;
}

/** CDDS-style: plain DUF/DSF text contains file_version; gzip payloads do not as text. */
bool looksPlainDazJson(const QByteArray& data)
{
	if (data.isEmpty() || isGzipMagic(data)) {
		return false;
	}
	return data.left(8192).contains("file_version");
}

bool writeGzipFile(const QByteArray& plain, const QString& destPath, QString* errorOut)
{
	const int flags =
		static_cast<int>(tdefl_create_comp_flags_from_zip_params(
			MZ_DEFAULT_COMPRESSION, -MZ_DEFAULT_WINDOW_BITS, MZ_DEFAULT_STRATEGY));
	size_t deflatedLen = 0;
	void* deflated = tdefl_compress_mem_to_heap(
		plain.constData(), static_cast<size_t>(plain.size()), &deflatedLen, flags);
	if (!deflated || deflatedLen == 0) {
		if (deflated) {
			mz_free(deflated);
		}
		if (errorOut) {
			*errorOut = QStringLiteral("gzip deflate failed: %1").arg(destPath);
		}
		return false;
	}

	const mz_ulong crc = mz_crc32(MZ_CRC32_INIT,
								  reinterpret_cast<const unsigned char*>(plain.constData()),
								  static_cast<size_t>(plain.size()));
	const quint32 isize = static_cast<quint32>(plain.size());

	QByteArray out;
	out.reserve(static_cast<int>(deflatedLen) + 18);
	out.append(char(0x1f));
	out.append(char(0x8b));
	out.append(char(0x08)); // deflate
	out.append(char(0x00)); // flags
	out.append(char(0x00));
	out.append(char(0x00));
	out.append(char(0x00));
	out.append(char(0x00)); // mtime
	out.append(char(0x00)); // xfl
	out.append(char(0xff)); // OS
	out.append(static_cast<const char*>(deflated), static_cast<int>(deflatedLen));
	mz_free(deflated);

	char trailer[8];
	trailer[0] = char(crc & 0xff);
	trailer[1] = char((crc >> 8) & 0xff);
	trailer[2] = char((crc >> 16) & 0xff);
	trailer[3] = char((crc >> 24) & 0xff);
	trailer[4] = char(isize & 0xff);
	trailer[5] = char((isize >> 8) & 0xff);
	trailer[6] = char((isize >> 16) & 0xff);
	trailer[7] = char((isize >> 24) & 0xff);
	out.append(trailer, 8);

	QDir().mkpath(QFileInfo(destPath).absolutePath());
	QFile f(destPath);
	if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		if (errorOut) {
			*errorOut = QStringLiteral("Cannot write gzip: %1").arg(destPath);
		}
		return false;
	}
	if (f.write(out) != out.size()) {
		if (errorOut) {
			*errorOut = QStringLiteral("Short write gzip: %1").arg(destPath);
		}
		return false;
	}
	return true;
}

int gzipUncompressedDufDsfInTree(const QString& contentRoot, QString* errorOut)
{
	int count = 0;
	QDirIterator it(contentRoot, QDir::Files, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		it.next();
		const QString lowerPath = it.filePath().toLower();
		if (lowerPath.endsWith(QLatin1String(".djl"))) {
			continue; // Daz JSON Link — never gzip
		}
		const QString suffix = it.fileInfo().suffix().toLower();
		if (suffix != QLatin1String("duf") && suffix != QLatin1String("dsf")) {
			continue;
		}
		QFile file(it.filePath());
		if (!file.open(QIODevice::ReadOnly)) {
			if (errorOut) {
				*errorOut = QStringLiteral("Cannot read for gzip: %1").arg(it.filePath());
			}
			return -1;
		}
		const QByteArray raw = file.readAll();
		file.close();
		if (!looksPlainDazJson(raw)) {
			continue;
		}
		if (!writeGzipFile(raw, it.filePath(), errorOut)) {
			return -1;
		}
		++count;
	}
	return count;
}

QString padSku8(const QString& sku)
{
	QString digits;
	for (const QChar ch : sku.trimmed()) {
		if (ch.isDigit()) {
			digits.append(ch);
		}
	}
	if (digits.isEmpty()) {
		digits = QStringLiteral("00000000");
	}
	if (digits.size() > 8) {
		digits = digits.right(8);
	}
	return digits.rightJustified(8, QLatin1Char('0'));
}

QString sanitizeDimZipProductName(QString s)
{
	// DIM package naming: product segment is alphanumeric only (docs.daz3d.com
	// package_naming — no spaces/specials). Strip dashes, underscores, and others.
	QString out;
	out.reserve(s.size());
	for (const QChar ch : s.trimmed()) {
		if (ch.isLetterOrNumber()) {
			out.append(ch);
		}
	}
	return out;
}

QString dimZipFileName(const MetadataModel& draft, const PackageBuildOptions& options)
{
	QString code = options.vendorCode.trimmed().toUpper();
	if (code.isEmpty()) {
		code = QStringLiteral("FREE");
	}
	const QString sku8 = padSku8(options.sku.isEmpty() ? draft.productToken() : options.sku);
	int index = options.packageIndex > 0 ? options.packageIndex : 1;
	if (index > 99) {
		index = 99;
	}
	QString name = sanitizeDimZipProductName(draft.productName());
	if (name.isEmpty()) {
		name = QStringLiteral("Product");
	}
	return QStringLiteral("%1%2-%3_%4.zip")
		.arg(code, sku8)
		.arg(index, 2, 10, QLatin1Char('0'))
		.arg(name);
}

} // namespace

PackageBuildResult buildDimPackage(const MetadataModel& draftIn,
								   const QString& extractContentRoot,
								   const QString& outputDir,
								   const QString& productImageStaged,
								   const PackageBuildOptions& options)
{
	PackageBuildResult result;
	MetadataModel draft = draftIn;
	ensureProductIdentity(&draft);

	const QString packageRoot = QDir(outputDir).filePath(QStringLiteral("dim_root"));
	if (QDir(packageRoot).exists()) {
		if (!QDir(packageRoot).removeRecursively()) {
			result.error = QStringLiteral("Could not remove prior DIM staging root: %1")
				.arg(packageRoot);
			return result;
		}
	}
	if (QFileInfo::exists(packageRoot)) {
		result.error = QStringLiteral("Prior DIM staging path still exists after cleanup: %1")
			.arg(packageRoot);
		return result;
	}
	if (!QDir().mkpath(packageRoot) || !QDir(packageRoot).exists()) {
		result.error = QStringLiteral("Could not create clean DIM staging root: %1")
			.arg(packageRoot);
		return result;
	}
	if (!QDir(packageRoot).entryList(QDir::AllEntries | QDir::NoDotAndDotDot).isEmpty()) {
		result.error = QStringLiteral("DIM staging root was not empty after creation: %1")
			.arg(packageRoot);
		return result;
	}
	const QString contentDest = QDir(packageRoot).filePath(QStringLiteral("Content"));

	QString inventoryRoot = extractContentRoot;
	if (inventoryRoot.isEmpty() || !QDir(inventoryRoot).exists()) {
		inventoryRoot = draft.contentRoot();
	}
	if (inventoryRoot.isEmpty() || !QDir(inventoryRoot).exists()) {
		result.error = QStringLiteral("No Content/ tree to stage");
		return result;
	}

	QString err;
	if (!copyDirectoryRecursive(inventoryRoot, contentDest, &err)) {
		result.error = err;
		return result;
	}

	if (!purgeForeignSupportMetadata(contentDest, &err)) {
		result.error = err;
		return result;
	}

	if (options.gzipUncompressedDufDsf) {
		const int gzipped = gzipUncompressedDufDsfInTree(contentDest, &err);
		if (gzipped < 0) {
			result.error = err;
			return result;
		}
		result.gzippedFileCount = gzipped;
	}

	const QString base = supportBaseName(draft);
	result.supportBaseName = base;
	const QString supportRel = QStringLiteral("Runtime/Support/") + base;
	const QString supportDsxPath = QDir(contentDest).filePath(supportRel + QStringLiteral(".dsx"));
	const QString supportDsaPath = QDir(contentDest).filePath(supportRel + QStringLiteral(".dsa"));
	const QString supportJpgPath = QDir(contentDest).filePath(supportRel + QStringLiteral(".jpg"));

	const QString dsxXml =
		writeSupportDsx(&draft, supportRel + QStringLiteral(".dsx"), contentDest, &err);
	if (dsxXml.isEmpty()) {
		result.error = err.isEmpty() ? QStringLiteral("Support DSX generation failed") : err;
		return result;
	}
	if (!writeTextFile(supportDsxPath, dsxXml, &err)) {
		result.error = err;
		return result;
	}
	if (!writeTextFile(supportDsaPath, supportDsaScript(), &err)) {
		result.error = err;
		return result;
	}

	if (!productImageStaged.isEmpty() && QFileInfo::exists(productImageStaged)) {
		QDir().mkpath(QFileInfo(supportJpgPath).absolutePath());
		if (QFile::exists(supportJpgPath)) {
			QFile::remove(supportJpgPath);
		}
		if (!QFile::copy(productImageStaged, supportJpgPath)) {
			result.error =
				QStringLiteral("Failed to copy product image to %1").arg(supportJpgPath);
			return result;
		}
		result.supportJpgPath = supportJpgPath;
	}

	const QStringList contentFiles = listFilesRelative(contentDest);
	const QString manifestXml = writeManifest(draft.globalId(), contentFiles);
	const QString supplementXml = writeSupplement(draft);
	const QString manifestPath = QDir(packageRoot).filePath(QStringLiteral("Manifest.dsx"));
	const QString supplementPath = QDir(packageRoot).filePath(QStringLiteral("Supplement.dsx"));
	if (!writeTextFile(manifestPath, manifestXml, &err)) {
		result.error = err;
		return result;
	}
	if (!writeTextFile(supplementPath, supplementXml, &err)) {
		result.error = err;
		return result;
	}

	const QString zipName = dimZipFileName(draft, options);
	const QString zipPath = QDir(outputDir).filePath(zipName);
	if (!zipDirectoryContents(packageRoot, zipPath, &err)) {
		result.error = err;
		return result;
	}

	result.packageRoot = packageRoot;
	result.supportDsxPath = supportDsxPath;
	result.supportDsaPath = supportDsaPath;
	result.zipPath = zipPath;
	result.manifestFileCount = contentFiles.size();
	result.ok = true;
	return result;
}

} // namespace tmbi
