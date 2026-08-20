#include "tmbi/Framing.h"

#include <QtEndian>
#include <cstring>

namespace tmbi {

bool Framing::writeMessage(QIODevice* device, const QByteArray& payload)
{
	if (!device) {
		return false;
	}

	const quint32 len = static_cast<quint32>(payload.size());
	char header[4];
	qToLittleEndian(len, header);

	if (device->write(header, 4) != 4) {
		return false;
	}
	if (payload.isEmpty()) {
		return true;
	}
	return device->write(payload) == payload.size();
}

std::optional<QByteArray> Framing::tryReadMessage(const QByteArray& chunk)
{
	m_buffer.append(chunk);

	while (true) {
		if (m_buffer.size() < 4) {
			return std::nullopt;
		}

		quint32 len = 0;
		std::memcpy(&len, m_buffer.constData(), 4);
		len = qFromLittleEndian(len);

		// Guard against corrupt / hostile lengths (drafts are metadata JSON, not packages).
		constexpr quint32 kMaxPayload = 16u * 1024u * 1024u;
		if (len > kMaxPayload) {
			m_buffer.clear();
			return std::nullopt;
		}

		const int total = static_cast<int>(4 + len);
		if (m_buffer.size() < total) {
			return std::nullopt;
		}

		const QByteArray payload = m_buffer.mid(4, static_cast<int>(len));
		m_buffer.remove(0, total);
		return payload;
	}
}

void Framing::reset()
{
	m_buffer.clear();
}

} // namespace tmbi
