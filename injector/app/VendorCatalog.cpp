#include "VendorCatalog.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIODevice>
#include <QRandomGenerator>
#include <QRegularExpression>

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <string>

namespace tmbi {
namespace {

QString fromStd(const std::string& s)
{
	return QString::fromUtf8(s.data(), static_cast<int>(s.size()));
}

} // namespace

const VendorEntry* VendorCatalog::findByCode(const QString& code) const
{
	const QString want = code.trimmed().toUpper();
	for (const VendorEntry& v : vendors) {
		if (v.code == want) {
			return &v;
		}
	}
	return nullptr;
}

const VendorEntry* VendorCatalog::findByStoreId(const QString& storeId) const
{
	for (const VendorEntry& v : vendors) {
		if (QString::compare(v.storeId, storeId, Qt::CaseInsensitive) == 0) {
			return &v;
		}
	}
	return nullptr;
}

QString productTokenFromSku(const QString& sku)
{
	QString s = sku.trimmed();
	if (s.isEmpty()) {
		return {};
	}
	bool allDigits = true;
	for (const QChar ch : s) {
		if (!ch.isDigit()) {
			allDigits = false;
			break;
		}
	}
	if (!allDigits) {
		return s;
	}
	// Strip leading zeros; keep a single 0 if the value is zero.
	while (s.size() > 1 && s.startsWith(QLatin1Char('0'))) {
		s.remove(0, 1);
	}
	return s;
}

QString generateRandomSku()
{
	// DIM-style 8-digit field. Operator-generated — not a claimed DAZ store SKU.
	const int n = QRandomGenerator::global()->bounded(0, 100000000);
	return QString::number(n).rightJustified(8, QLatin1Char('0'));
}

QStringList parseArtistsList(const QString& text)
{
	QStringList out;
	const QStringList parts = text.split(QLatin1Char(','), Qt::SkipEmptyParts);
	for (const QString& part : parts) {
		const QString t = part.trimmed();
		if (t.isEmpty() || out.contains(t)) {
			continue;
		}
		out.append(t);
	}
	return out;
}

QString defaultVendorsPath()
{
	return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("config/vendors.yaml"));
}

bool loadVendorCatalog(const QString& absolutePath, VendorCatalog* out, QString* errorOut)
{
	if (!out) {
		return false;
	}
	*out = VendorCatalog{};
	if (!QFileInfo::exists(absolutePath)) {
		if (errorOut) {
			*errorOut = QStringLiteral("Vendor catalog missing: %1").arg(absolutePath);
		}
		return false;
	}

	try {
		QFile file(absolutePath);
		if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
			if (errorOut) {
				*errorOut = QStringLiteral("Cannot read vendor catalog: %1").arg(absolutePath);
			}
			return false;
		}
		const QByteArray bytes = file.readAll();
		const YAML::Node root = YAML::Load(std::string(bytes.constData(), static_cast<size_t>(bytes.size())));
		if (root["max_prefix_length"]) {
			out->maxPrefixLength = root["max_prefix_length"].as<int>();
		}
		const YAML::Node list = root["vendors"];
		if (!list || !list.IsSequence()) {
			if (errorOut) {
				*errorOut = QStringLiteral("%1: missing vendors sequence").arg(absolutePath);
			}
			return false;
		}
		for (const auto& node : list) {
			VendorEntry e;
			e.code = fromStd(node["code"].as<std::string>()).trimmed().toUpper();
			e.storeId = fromStd(node["store_id"].as<std::string>()).trimmed();
			if (e.code.isEmpty() || e.storeId.isEmpty()) {
				continue;
			}
			if (e.code.size() > out->maxPrefixLength) {
				continue;
			}
			out->vendors.append(e);
		}
	} catch (const YAML::Exception& ex) {
		if (errorOut) {
			*errorOut = QStringLiteral("%1: %2").arg(absolutePath, fromStd(ex.msg));
		}
		return false;
	}

	if (out->vendors.isEmpty()) {
		if (errorOut) {
			*errorOut = QStringLiteral("%1: no usable vendors").arg(absolutePath);
		}
		return false;
	}

	std::sort(out->vendors.begin(),
			  out->vendors.end(),
			  [](const VendorEntry& a, const VendorEntry& b) {
				  if (a.code.size() != b.code.size()) {
					  return a.code.size() > b.code.size();
				  }
				  return a.code < b.code;
			  });
	return true;
}

DimZipNameParts parseDimZipFileName(const QString& zipPathOrName, const VendorCatalog& catalog)
{
	DimZipNameParts result;
	QString base = QFileInfo(zipPathOrName).completeBaseName().trimmed();
	if (base.isEmpty()) {
		result.error = QStringLiteral("Empty zip name");
		return result;
	}

	const QString upper = base.toUpper();
	const VendorEntry* matched = nullptr;
	for (const VendorEntry& v : catalog.vendors) {
		if (upper.startsWith(v.code)) {
			matched = &v;
			break; // catalog sorted longest-first
		}
	}
	if (!matched) {
		result.error = QStringLiteral("No vendor prefix matched");
		return result;
	}

	const QString rest = base.mid(matched->code.size());
	// <CODE><8-digit SKU>-<2-digit index>_<Product Name>
	static const QRegularExpression re(
		QStringLiteral(R"(^(\d{8})-(\d{2})_(.+)$)"));
	const QRegularExpressionMatch m = re.match(rest);
	if (!m.hasMatch()) {
		result.error =
			QStringLiteral(
				"Expected <CODE><8-digit SKU>-<2-digit index>_<Product Name> after prefix %1")
				.arg(matched->code);
		return result;
	}

	result.ok = true;
	result.vendorCode = matched->code;
	result.storeId = matched->storeId;
	result.sku8 = m.captured(1);
	result.productToken = productTokenFromSku(result.sku8);
	result.packageIndex = m.captured(2).toInt();
	result.productName = m.captured(3).trimmed();
	result.productName.replace(QLatin1Char('_'), QLatin1Char(' '));
	while (result.productName.contains(QStringLiteral("  "))) {
		result.productName.replace(QStringLiteral("  "), QStringLiteral(" "));
	}
	return result;
}

} // namespace tmbi
