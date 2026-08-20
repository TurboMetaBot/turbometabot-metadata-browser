#pragma once

#include <QImage>
#include <QString>

namespace tmbi {

/** CDDS / DIM product-card size (10:13). Always emit exactly this canvas. */
inline constexpr int kProductImageW = 380;
inline constexpr int kProductImageH = 494;

bool isHttpUrl(const QString& text);
bool isImageFileSuffix(const QString& suffix);

/** Scale to fit inside 380×494; center on black (letterbox / pillarbox). */
QImage letterboxProductImage(const QImage& src);

bool loadImageFromFile(const QString& absolutePath, QImage* out, QString* errorOut);

/**
	Download http(s) image bytes and decode. Uses a local QEventLoop (OK off Studio thread;
	app / headless only).
*/
bool loadImageFromUrl(const QString& url, QImage* out, QString* errorOut);

/** Local path or http(s) URL. */
bool loadProductImageSource(const QString& pathOrUrl, QImage* out, QString* errorOut);

/** Load → letterbox → write JPEG (quality 95) to destPath. */
bool stageProductImage(const QString& pathOrUrl, const QString& destJpegPath, QString* errorOut);

bool writeProductJpeg(const QImage& letterboxed, const QString& destPath, QString* errorOut);

} // namespace tmbi
