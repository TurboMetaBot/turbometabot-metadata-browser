#pragma once

#include "tmbi/MetadataModel.h"

#include <QString>

namespace tmbi {

struct PackageBuildOptions
{
	/** Gzip plain-text .duf/.dsf in the staged Content tree (skip already-gzipped). */
	bool gzipUncompressedDufDsf = false;
	/** Vendor DIM code from vendors.yaml (e.g. IM, FREE) for zip filename. */
	QString vendorCode;
	/** Raw intake SKU (padded to 8 digits in the zip name). */
	QString sku;
	/** DIM package index (usually 1). */
	int packageIndex = 1;
};

struct PackageBuildResult
{
	bool ok = false;
	QString error;
	/** Absolute: …/package/dim_root with Manifest, Supplement, Content/. */
	QString packageRoot;
	/** Absolute path to the written ContentDBInstall .dsx. */
	QString supportDsxPath;
	/** Absolute path to the companion Support .dsa importer script. */
	QString supportDsaPath;
	/** Absolute path to Support product JPG when written (optional). */
	QString supportJpgPath;
	/** Absolute path to the DIM zip (package-root contents). */
	QString zipPath;
	QString supportBaseName;
	int manifestFileCount = 0;
	int gzippedFileCount = 0;
};

/**
	Stage a full DIM package root and compress it (TMBI-63/66):

	1. Copy extract Content/ → dim_root/Content/
	2. Optionally gzip uncompressed .duf/.dsf in the staged tree
	3. Write Runtime/Support .dsx/.dsa/(optional .jpg)
	4. Write Manifest.dsx + Supplement.dsx at package root
	5. Zip package-root contents → <CODE><SKU>-<idx>_<Name>.zip

	Does not mutate the session extract tree. Live DIM install remains TMBI-68.
*/
PackageBuildResult buildDimPackage(const MetadataModel& draft,
								   const QString& extractContentRoot,
								   const QString& outputDir,
								   const QString& productImageStaged = QString(),
								   const PackageBuildOptions& options = PackageBuildOptions());

} // namespace tmbi
