#include "DufReader.h"

#include <QFile>
#include <QIODevice>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>

#include <miniz.h>

namespace tmbi {
namespace {

int skipGzipHeader(const QByteArray& input)
{
	// RFC 1952: ID1 ID2 CM FLG MTIME(4) XFL OS  then optional fields
	if (input.size() < 10) {
		return -1;
	}
	const auto* p = reinterpret_cast<const unsigned char*>(input.constData());
	if (p[0] != 0x1f || p[1] != 0x8b) {
		return -1;
	}
	const unsigned char flg = p[3];
	int pos = 10;
	if (flg & 0x04) { // FEXTRA
		if (pos + 2 > input.size()) {
			return -1;
		}
		const int xlen = p[pos] | (p[pos + 1] << 8);
		pos += 2 + xlen;
	}
	if (flg & 0x08) { // FNAME
		while (pos < input.size() && p[pos] != 0) {
			++pos;
		}
		++pos;
	}
	if (flg & 0x10) { // FCOMMENT
		while (pos < input.size() && p[pos] != 0) {
			++pos;
		}
		++pos;
	}
	if (flg & 0x02) { // FHCRC
		pos += 2;
	}
	if (pos >= input.size()) {
		return -1;
	}
	return pos;
}

void collectExtrasTypes(const QJsonValue& node, QStringList* out)
{
	if (!out) {
		return;
	}
	if (node.isObject()) {
		const QJsonObject obj = node.toObject();
		if (obj.contains(QStringLiteral("type")) && obj.value(QStringLiteral("type")).isString()) {
			const QString t = obj.value(QStringLiteral("type")).toString();
			if (!t.isEmpty() && !out->contains(t)) {
				out->append(t);
			}
		}
		for (auto it = obj.begin(); it != obj.end(); ++it) {
			collectExtrasTypes(it.value(), out);
		}
	} else if (node.isArray()) {
		const QJsonArray arr = node.toArray();
		for (const QJsonValue& v : arr) {
			collectExtrasTypes(v, out);
		}
	}
}

void collectSceneNodes(const QJsonObject& root, QVector<DufSceneNodeEvidence>* out)
{
	if (!out) {
		return;
	}
	const QJsonArray nodes = root.value(QStringLiteral("scene"))
							 .toObject()
							 .value(QStringLiteral("nodes"))
							 .toArray();
	for (const QJsonValue& value : nodes) {
		if (!value.isObject()) {
			continue;
		}
		const QJsonObject obj = value.toObject();
		DufSceneNodeEvidence node;
		node.id = obj.value(QStringLiteral("id")).toString();
		node.name = obj.value(QStringLiteral("name")).toString();
		node.label = obj.value(QStringLiteral("label")).toString();
		node.url = obj.value(QStringLiteral("url")).toString();
		node.parent = obj.value(QStringLiteral("parent")).toString();

		const int fragmentAt = node.url.lastIndexOf(QLatin1Char('#'));
		if (fragmentAt > 0) {
			const QString path = node.url.left(fragmentAt);
			const QString fragment = node.url.mid(fragmentAt + 1);
			if (path.startsWith(QStringLiteral("/data/"), Qt::CaseInsensitive)
				&& path.endsWith(QStringLiteral(".dsf"), Qt::CaseInsensitive)
				&& !fragment.isEmpty()) {
				node.externalDsf = true;
				node.dsfPath = path;
				node.nodeFragment = fragment;
			}
		}
		out->append(node);
	}
}

} // namespace

QByteArray inflateIfGzip(const QByteArray& input, bool* wasGzip, QString* errorOut)
{
	if (wasGzip) {
		*wasGzip = false;
	}
	if (input.isEmpty()) {
		if (errorOut) {
			*errorOut = QStringLiteral("empty file");
		}
		return {};
	}

	const auto* p = reinterpret_cast<const unsigned char*>(input.constData());
	if (input.size() >= 2 && p[0] == 0x1f && p[1] == 0x8b) {
		const int deflateStart = skipGzipHeader(input);
		if (deflateStart < 0) {
			if (errorOut) {
				*errorOut = QStringLiteral("invalid gzip header");
			}
			return {};
		}
		// CRC32 + ISIZE trailer is 8 bytes; tinfl wants raw deflate (no zlib header).
		const size_t srcLen = static_cast<size_t>(input.size() - deflateStart);
		if (srcLen < 8) {
			if (errorOut) {
				*errorOut = QStringLiteral("gzip payload too short");
			}
			return {};
		}
		// Pass whole remainder including trailer; tinfl stops at end of deflate stream.
		size_t outLen = 0;
		void* outPtr = tinfl_decompress_mem_to_heap(
			input.constData() + deflateStart,
			srcLen,
			&outLen,
			TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
		if (!outPtr || outLen == 0) {
			if (outPtr) {
				mz_free(outPtr);
			}
			if (errorOut) {
				*errorOut = QStringLiteral("gzip inflate failed");
			}
			return {};
		}
		QByteArray out(static_cast<const char*>(outPtr), static_cast<int>(outLen));
		mz_free(outPtr);
		if (wasGzip) {
			*wasGzip = true;
		}
		return out;
	}

	return input;
}

DufFeatures readDufFeatures(const QString& absolutePath)
{
	DufFeatures feat;
	feat.attempted = true;

	QFile file(absolutePath);
	if (!file.open(QIODevice::ReadOnly)) {
		feat.error = QStringLiteral("could not open file");
		return feat;
	}
	const QByteArray raw = file.readAll();
	file.close();

	QString inflateError;
	bool wasGzip = false;
	const QByteArray jsonBytes = inflateIfGzip(raw, &wasGzip, &inflateError);
	feat.wasGzip = wasGzip;
	if (jsonBytes.isEmpty()) {
		feat.error = inflateError.isEmpty() ? QStringLiteral("empty after inflate") : inflateError;
		return feat;
	}

	QJsonParseError parseError;
	const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &parseError);
	if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
		feat.error = QStringLiteral("JSON parse: %1").arg(parseError.errorString());
		return feat;
	}

	const QJsonObject root = doc.object();
	const QJsonObject assetInfo = root.value(QStringLiteral("asset_info")).toObject();
	feat.assetInfoType = assetInfo.value(QStringLiteral("type")).toString();
	const QJsonObject contributor = assetInfo.value(QStringLiteral("contributor")).toObject();
	feat.contributorAuthor = contributor.value(QStringLiteral("author")).toString().trimmed();
	collectSceneNodes(root, &feat.sceneNodes);

	// Prefer material/library extras when present; also walk common DUF containers.
	const QJsonObject material = root.value(QStringLiteral("material")).toObject();
	if (!material.isEmpty()) {
		collectExtrasTypes(material.value(QStringLiteral("extras")), &feat.extrasTypes);
	}
	const QJsonObject library = root.value(QStringLiteral("library")).toObject();
	if (!library.isEmpty()) {
		collectExtrasTypes(library.value(QStringLiteral("extras")), &feat.extrasTypes);
	}
	// Fallback: any extras.type under the document (covers nested wearable/material layouts).
	if (feat.extrasTypes.isEmpty()) {
		collectExtrasTypes(root, &feat.extrasTypes);
	}

	feat.parsed = true;
	return feat;
}

} // namespace tmbi
