#include "ProductImage.h"

#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QUrl>

namespace tmbi {
namespace {

bool decodeImageBytes(const QByteArray& bytes, QImage* out, QString* errorOut)
{
	if (!out) {
		return false;
	}
	QImage img;
	if (!img.loadFromData(bytes) || img.isNull()) {
		if (errorOut) {
			*errorOut = QStringLiteral("Could not decode image data.");
		}
		return false;
	}
	*out = img.convertToFormat(QImage::Format_RGB32);
	return true;
}

} // namespace

bool isHttpUrl(const QString& text)
{
	const QString t = text.trimmed();
	return t.startsWith(QLatin1String("http://"), Qt::CaseInsensitive)
		   || t.startsWith(QLatin1String("https://"), Qt::CaseInsensitive);
}

bool isImageFileSuffix(const QString& suffix)
{
	const QString s = suffix.toLower();
	return s == QLatin1String("jpg") || s == QLatin1String("jpeg") || s == QLatin1String("png")
		   || s == QLatin1String("bmp") || s == QLatin1String("webp") || s == QLatin1String("tif")
		   || s == QLatin1String("tiff");
}

QImage letterboxProductImage(const QImage& src)
{
	QImage canvas(kProductImageW, kProductImageH, QImage::Format_RGB32);
	canvas.fill(Qt::black);
	if (src.isNull()) {
		return canvas;
	}
	const QImage scaled =
		src.scaled(kProductImageW, kProductImageH, Qt::KeepAspectRatio, Qt::SmoothTransformation);
	const int x = (kProductImageW - scaled.width()) / 2;
	const int y = (kProductImageH - scaled.height()) / 2;
	QPainter p(&canvas);
	p.drawImage(x, y, scaled);
	p.end();
	return canvas;
}

bool loadImageFromFile(const QString& absolutePath, QImage* out, QString* errorOut)
{
	if (!out) {
		return false;
	}
	const QFileInfo fi(absolutePath);
	if (!fi.exists() || !fi.isFile()) {
		if (errorOut) {
			*errorOut = QStringLiteral("Image file not found: %1").arg(absolutePath);
		}
		return false;
	}
	QImage img;
	if (!img.load(absolutePath) || img.isNull()) {
		if (errorOut) {
			*errorOut = QStringLiteral("Could not load image: %1").arg(absolutePath);
		}
		return false;
	}
	*out = img.convertToFormat(QImage::Format_RGB32);
	return true;
}

bool loadImageFromUrl(const QString& urlText, QImage* out, QString* errorOut)
{
	if (!out) {
		return false;
	}
	const QUrl url(urlText.trimmed());
	if (!url.isValid() || (url.scheme() != QLatin1String("http") && url.scheme() != QLatin1String("https"))) {
		if (errorOut) {
			*errorOut = QStringLiteral("Invalid image URL.");
		}
		return false;
	}

	QNetworkAccessManager nam;
	QNetworkRequest req(url);
	req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
					 QNetworkRequest::NoLessSafeRedirectPolicy);
	QNetworkReply* reply = nam.get(req);

	QEventLoop loop;
	QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
	loop.exec();

	if (reply->error() != QNetworkReply::NoError) {
		if (errorOut) {
			*errorOut = QStringLiteral("Download failed: %1").arg(reply->errorString());
		}
		reply->deleteLater();
		return false;
	}
	const QByteArray bytes = reply->readAll();
	reply->deleteLater();
	return decodeImageBytes(bytes, out, errorOut);
}

bool loadProductImageSource(const QString& pathOrUrl, QImage* out, QString* errorOut)
{
	const QString src = pathOrUrl.trimmed();
	if (src.isEmpty()) {
		if (errorOut) {
			*errorOut = QStringLiteral("No product image path or URL.");
		}
		return false;
	}
	if (isHttpUrl(src)) {
		return loadImageFromUrl(src, out, errorOut);
	}
	return loadImageFromFile(src, out, errorOut);
}

bool writeProductJpeg(const QImage& letterboxed, const QString& destPath, QString* errorOut)
{
	QDir().mkpath(QFileInfo(destPath).absolutePath());
	if (!letterboxed.save(destPath, "JPG", 95)) {
		if (errorOut) {
			*errorOut = QStringLiteral("Failed to write JPEG: %1").arg(destPath);
		}
		return false;
	}
	return true;
}

bool stageProductImage(const QString& pathOrUrl, const QString& destJpegPath, QString* errorOut)
{
	QImage src;
	if (!loadProductImageSource(pathOrUrl, &src, errorOut)) {
		return false;
	}
	return writeProductJpeg(letterboxProductImage(src), destJpegPath, errorOut);
}

} // namespace tmbi
