#include "MetadataReader.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QXmlStreamReader>

namespace tmbi {
namespace {

QString normalizeAssetKey(QString value)
{
	value.replace(QLatin1Char('\\'), QLatin1Char('/'));
	while (value.startsWith(QLatin1Char('/'))) {
		value.remove(0, 1);
	}
	if (value.startsWith(QStringLiteral("Content/"), Qt::CaseInsensitive)) {
		value = value.mid(static_cast<int>(QStringLiteral("Content/").size()));
	}
	return value;
}

void putAttrValue(QVariantMap* map, const QString& key, const QXmlStreamAttributes& attrs)
{
	if (!map) {
		return;
	}
	if (attrs.hasAttribute(QStringLiteral("VALUE"))) {
		map->insert(key, attrs.value(QStringLiteral("VALUE")).toString());
	}
}

bool parseSupportDsx(const QString& path, PackageMetadataHints* hints)
{
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
		hints->warnings.append(QStringLiteral("Support unreadable: %1").arg(path));
		return false;
	}

	QXmlStreamReader xml(&file);
	QVariantMap* currentAsset = nullptr;
	bool inProducts = false;
	bool sawInstall = false;

	while (!xml.atEnd()) {
		const auto token = xml.readNext();
		if (token == QXmlStreamReader::StartElement) {
			const QString name = xml.name().toString();
			const QXmlStreamAttributes attrs = xml.attributes();

			if (name.compare(QStringLiteral("ContentDBInstall"), Qt::CaseInsensitive) == 0) {
				sawInstall = true;
			} else if (name.compare(QStringLiteral("Products"), Qt::CaseInsensitive) == 0) {
				inProducts = true;
			} else if (inProducts
					   && name.compare(QStringLiteral("Product"), Qt::CaseInsensitive) == 0) {
				if (attrs.hasAttribute(QStringLiteral("VALUE"))) {
					hints->productName = attrs.value(QStringLiteral("VALUE")).toString();
				}
			} else if (name.compare(QStringLiteral("ProductName"), Qt::CaseInsensitive) == 0) {
				if (attrs.hasAttribute(QStringLiteral("VALUE"))) {
					hints->productName = attrs.value(QStringLiteral("VALUE")).toString();
				}
			} else if (name.compare(QStringLiteral("Asset"), Qt::CaseInsensitive) == 0) {
				const QString key = normalizeAssetKey(attrs.value(QStringLiteral("VALUE")).toString());
				if (key.isEmpty()) {
					currentAsset = nullptr;
				} else {
					currentAsset = &hints->assetSupport[key];
					currentAsset->insert(QStringLiteral("asset"), key);
				}
			} else if (currentAsset) {
				if (name.compare(QStringLiteral("ContentType"), Qt::CaseInsensitive) == 0) {
					putAttrValue(currentAsset, QStringLiteral("content_type"), attrs);
				} else if (name.compare(QStringLiteral("Audience"), Qt::CaseInsensitive) == 0) {
					putAttrValue(currentAsset, QStringLiteral("audience"), attrs);
				} else if (name.compare(QStringLiteral("Category"), Qt::CaseInsensitive) == 0) {
					QStringList cats = currentAsset->value(QStringLiteral("categories")).toStringList();
					if (attrs.hasAttribute(QStringLiteral("VALUE"))) {
						cats.append(attrs.value(QStringLiteral("VALUE")).toString());
						currentAsset->insert(QStringLiteral("categories"), cats);
					}
				} else if (name.compare(QStringLiteral("Compatibility"), Qt::CaseInsensitive) == 0) {
					QStringList comps =
						currentAsset->value(QStringLiteral("compatibilities")).toStringList();
					if (attrs.hasAttribute(QStringLiteral("VALUE"))) {
						comps.append(attrs.value(QStringLiteral("VALUE")).toString());
						currentAsset->insert(QStringLiteral("compatibilities"), comps);
					}
				} else if (name.compare(QStringLiteral("CompatibilityBase"), Qt::CaseInsensitive)
						   == 0) {
					putAttrValue(currentAsset, QStringLiteral("compatibility_base"), attrs);
				}
			}
		} else if (token == QXmlStreamReader::EndElement) {
			const QString name = xml.name().toString();
			if (name.compare(QStringLiteral("Asset"), Qt::CaseInsensitive) == 0) {
				currentAsset = nullptr;
			} else if (name.compare(QStringLiteral("Products"), Qt::CaseInsensitive) == 0) {
				inProducts = false;
			}
		}
	}

	if (xml.hasError()) {
		hints->warnings.append(
			QStringLiteral("Support XML error in %1: %2").arg(path, xml.errorString()));
		return false;
	}
	return sawInstall;
}

void parseSimpleDsx(const QString& path, QVariantMap* out, QStringList* warnings, const char* label)
{
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
		if (warnings) {
			warnings->append(QStringLiteral("%1 unreadable: %2").arg(QLatin1String(label), path));
		}
		return;
	}
	QXmlStreamReader xml(&file);
	while (!xml.atEnd()) {
		if (xml.readNext() == QXmlStreamReader::StartElement) {
			const QString name = xml.name().toString();
			const QXmlStreamAttributes attrs = xml.attributes();
			if (attrs.hasAttribute(QStringLiteral("VALUE"))) {
				out->insert(name.toLower(), attrs.value(QStringLiteral("VALUE")).toString());
			}
		}
	}
	if (xml.hasError() && warnings) {
		warnings->append(QStringLiteral("%1 XML error in %2: %3")
							 .arg(QLatin1String(label), path, xml.errorString()));
	}
}

QStringList findSupportFiles(const QString& contentRoot)
{
	QStringList found;
	const QDir supportDir(QDir(contentRoot).filePath(QStringLiteral("Runtime/Support")));
	if (!supportDir.exists()) {
		return found;
	}
	const QFileInfoList files =
		supportDir.entryInfoList({QStringLiteral("*.dsx")}, QDir::Files, QDir::Name);
	for (const QFileInfo& fi : files) {
		found.append(fi.absoluteFilePath());
	}
	return found;
}

QString findBesideContent(const QString& extractRoot, const QString& contentRoot, const QString& name)
{
	const QString beside = QDir(contentRoot).absoluteFilePath(QStringLiteral("../") + name);
	if (QFileInfo::exists(beside)) {
		return QFileInfo(beside).absoluteFilePath();
	}
	const QString atExtract = QDir(extractRoot).absoluteFilePath(name);
	if (QFileInfo::exists(atExtract)) {
		return atExtract;
	}
	return {};
}

} // namespace

PackageMetadataHints readPackageMetadataHints(const QString& extractRoot, const QString& contentRoot)
{
	PackageMetadataHints hints;

	for (const QString& supportPath : findSupportFiles(contentRoot)) {
		if (parseSupportDsx(supportPath, &hints)) {
			hints.hasSupport = true;
		}
	}

	const QString manifestPath =
		findBesideContent(extractRoot, contentRoot, QStringLiteral("Manifest.dsx"));
	if (!manifestPath.isEmpty()) {
		parseSimpleDsx(manifestPath, &hints.manifestFields, &hints.warnings, "Manifest");
		hints.hasManifest = !hints.manifestFields.isEmpty();
	}

	const QString supplementPath =
		findBesideContent(extractRoot, contentRoot, QStringLiteral("Supplement.dsx"));
	if (!supplementPath.isEmpty()) {
		parseSimpleDsx(supplementPath, &hints.supplementFields, &hints.warnings, "Supplement");
		hints.hasSupplement = !hints.supplementFields.isEmpty();
		if (hints.productName.isEmpty()
			&& hints.supplementFields.contains(QStringLiteral("productname"))) {
			hints.productName = hints.supplementFields.value(QStringLiteral("productname")).toString();
		}
	}

	return hints;
}

} // namespace tmbi
