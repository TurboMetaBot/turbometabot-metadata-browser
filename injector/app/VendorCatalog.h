#pragma once

#include <QString>
#include <QVector>

namespace tmbi {

struct VendorEntry {
	QString code;	 // ALL CAPS prefix, e.g. IM
	QString storeId; // Support StoreID display name, e.g. "Daz 3D"
};

struct VendorCatalog {
	int maxPrefixLength = 7;
	QVector<VendorEntry> vendors;

	bool isEmpty() const { return vendors.isEmpty(); }
	const VendorEntry* findByCode(const QString& code) const;
	const VendorEntry* findByStoreId(const QString& storeId) const;
};

struct DimZipNameParts {
	bool ok = false;
	QString vendorCode;
	QString storeId;
	QString sku8;		  // exactly 8 digits from the filename
	QString productToken; // SKU with leading zeros stripped (CDDS-style)
	int packageIndex = 1;
	QString productName;  // underscores → spaces
	QString error;
};

struct ProductIdentityInput {
	QString storeId;
	QString vendorCode;
	QString sku;		  // raw SKU / Product ID from UI or filename
	QString productName;  // empty → keep inventory guess / parsed name
	QStringList artists;  // optional; empty → seed from DUF contributor.author
};

/** Split comma-separated artists; trim; drop empties; preserve first-seen order. */
QStringList parseArtistsList(const QString& text);

/** Load injector/config/vendors.yaml (beside exe: config/vendors.yaml). */
bool loadVendorCatalog(const QString& absolutePath, VendorCatalog* out, QString* errorOut);

/** Strip leading zeros from an all-digit SKU; non-numeric returned trimmed. */
QString productTokenFromSku(const QString& sku);

/** Eight-digit SKU for packs with no store id (fills the intake SKU field). */
QString generateRandomSku();

/**
	Parse DIM zip basename: <CODE><8-digit SKU>-<2-digit index>_<Product Name>
	Longest vendor code wins. packageIndex > 1 is parsed but multi-DIM is out of scope.
*/
DimZipNameParts parseDimZipFileName(const QString& zipPathOrName, const VendorCatalog& catalog);

QString defaultVendorsPath();

} // namespace tmbi
