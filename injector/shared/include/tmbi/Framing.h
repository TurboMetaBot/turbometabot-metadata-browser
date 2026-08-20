#pragma once

#include <QByteArray>
#include <QIODevice>
#include <optional>

namespace tmbi {

/**
	Length-prefixed framing for the Injector named pipe.

	On the wire: 4-byte little-endian uint32 payload length, then payload bytes
	(UTF-8 JSON for the session protocol).
*/
class Framing
{
public:
	/** Write one framed message. Returns false on short write. */
	static bool writeMessage(QIODevice* device, const QByteArray& payload);

	/**
		Feed newly available bytes into the decoder.
		Returns a completed payload when a full frame is available; otherwise nullopt.
	*/
	std::optional<QByteArray> tryReadMessage(const QByteArray& chunk);

	void reset();

private:
	QByteArray m_buffer;
};

} // namespace tmbi
