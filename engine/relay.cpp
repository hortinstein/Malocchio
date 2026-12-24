// Transport only. Discovery, turns and gameplay belong to DevilutionX.
#include <atomic>
#include <cstring>
#include <emscripten.h>
#include "dvlnet/base_protocol.h"
#include "dvlnet/cdwrap.h"
#include "storm/storm_net.hpp"

namespace {
using namespace devilution;
using namespace devilution::net;

// Single producer / consumer per ring. The native side is serialized by
// storm_net's mutex, the other side runs in an independent Web Worker.
constexpr unsigned Capacity = 256;
struct Slot {
	uint32_t peer, length;
	uint8_t bytes[2048];
};
struct Ring {
	std::atomic<unsigned> read {}, write {};
	Slot slots[Capacity];
};
struct Shared {
	std::atomic<unsigned> online {}, peers {}, gone {};
	Ring incoming, outgoing;
} state;
static_assert(sizeof(Slot) == 2056 && sizeof(Ring) == 8 + 2056 * Capacity);
static_assert(offsetof(Shared, incoming) == 12);

bool enqueue(unsigned dest, const buffer_t &data)
{
	auto &queue = state.outgoing;
	unsigned index = queue.write;
	auto &slot = queue.slots[index];
	unsigned next = (index + 1) % Capacity;
	if (!state.online || data.empty() || data.size() > sizeof(slot.bytes) || next == queue.read)
		return false;
	slot.peer = dest;
	slot.length = data.size();
	std::memcpy(slot.bytes, data.data(), data.size());
	queue.write = next;
	return true;
}

struct Transport {
	struct endpoint {
		uint8_t id = 0;
		explicit operator bool() const { return id != 0; }
		bool operator==(const endpoint &) const = default;
		bool operator<(const endpoint &rhs) const { return id < rhs.id; }
		buffer_t serialize() const { return { id }; }
		std::expected<void, PacketError> unserialize(const buffer_t &buf)
		{
			if (buf.size() != 1 || buf.front() < 1 || buf.front() > 4)
				return std::unexpected(PacketError("Invalid lobby endpoint"));
			id = buf.front();
			return {};
		}
	};
	std::expected<void, PacketError> send(const endpoint &peer, const buffer_t &data)
	{
		if (!peer || !enqueue(peer.id, data))
			return std::unexpected(PacketError("Lobby unavailable or queue full"));
		return {};
	}
	bool send_oob(const endpoint &peer, const buffer_t &data) const { return peer && enqueue(peer.id, data); }
	bool send_oob_mc(const buffer_t &data) const { return enqueue(0, data); }
	bool recv(endpoint &peer, buffer_t &data)
	{
		auto &queue = state.incoming;
		unsigned index = queue.read;
		if (index == queue.write)
			return false;
		const auto &slot = queue.slots[index];
		peer.id = slot.peer;
		data.assign(slot.bytes, slot.bytes + slot.length);
		queue.read = (index + 1) % Capacity;
		return true;
	}
	bool get_disconnected(endpoint &peer)
	{
		for (unsigned i = 1; i <= 4; ++i) {
			if (state.gone.fetch_and(~(1U << i)) & (1U << i)) {
				peer.id = i;
				return true;
			}
		}
		return false;
	}
	void disconnect(const endpoint &) {}
	std::expected<bool, PacketError> network_online() { return state.online.load() != 0; }
	std::expected<bool, PacketError> peers_ready() { return state.online.load() != 0; }
	bool is_peer_connected(const endpoint &peer) { return (state.peers & (1U << peer.id)) != 0; }
	std::optional<bool> is_peer_relayed(const endpoint &) const { return true; }
	std::optional<int> get_latency_to(const endpoint &) const { return {}; }
	static std::string make_default_gamename() { return "room"; }
};
} // namespace

bool InBrowserGame() { return provider == SELCONN_ZT && state.online; }

extern "C" {
EMSCRIPTEN_KEEPALIVE void MalocchioRelay()
{
	EM_ASM({ Module['attachLobby'](HEAPU8.buffer, $0); }, &state);
}
EMSCRIPTEN_KEEPALIVE int MalocchioPlayers()
{
	int count = 0;
	for (const auto &p : Players)
		count += p.plractive;
	return count;
}
// Read-only probe for the two-browser integration check.
EMSCRIPTEN_KEEPALIVE int MalocchioPeerTile(unsigned index)
{
	if (index >= Players.size() || !Players[index].plractive || !Players[index].isOnActiveLevel())
		return -1;
	const auto p = Players[index].position.tile;
	return (p.x << 8) | p.y;
}
bool __real__ZN10devilution16UiSelectProviderEPNS_8GameDataE(GameData *);
bool __wrap__ZN10devilution16UiSelectProviderEPNS_8GameDataE(GameData *data)
{
	if (!state.online)
		return __real__ZN10devilution16UiSelectProviderEPNS_8GameDataE(data);
	provider = SELCONN_ZT; // use the native discovery UI
	return SNetInitializeProvider(provider, data);
}
}
std::unique_ptr<abstract_net> NativeNet(provider_t) asm("__real__ZN10devilution3net12abstract_net7MakeNetEm");
std::unique_ptr<abstract_net> BrowserNet(provider_t) asm("__wrap__ZN10devilution3net12abstract_net7MakeNetEm");
std::unique_ptr<abstract_net> BrowserNet(provider_t type)
{
	if (type == SELCONN_ZT && state.online)
		return std::make_unique<cdwrap>([] { return std::make_unique<base_protocol<Transport>>(); });
	return NativeNet(type);
}
