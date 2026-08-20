#include "FeatureSet.h"

namespace tmbi {

QStringList tokenizeText(const QString& text, bool caseInsensitive)
{
	QStringList tokens;
	QString current;
	auto flush = [&]() {
		if (current.isEmpty()) {
			return;
		}
		tokens.append(caseInsensitive ? current.toLower() : current);
		current.clear();
	};

	for (const QChar ch : text) {
		if (ch.isLetterOrNumber()) {
			current.append(ch);
		} else {
			// Underscore, hyphen, spaces, dots, slashes, etc. are boundaries.
			flush();
		}
	}
	flush();
	return tokens;
}

QStringList pathSegmentsFromRelative(const QString& relativePath)
{
	const QString normalized = QString(relativePath).replace(QLatin1Char('\\'), QLatin1Char('/'));
	QStringList parts = normalized.split(QLatin1Char('/'), Qt::SkipEmptyParts);
	return parts;
}

} // namespace tmbi
