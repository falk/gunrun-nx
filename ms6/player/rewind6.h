// Rewind (Training) as in the other games: a moment of the game every tenth of a second, about a minute and a half of them. The newest is kept
// whole; of each older one only what was another in it, packed, by a thread of its own. The game itself waits for the writing of a moment alone.
#pragma once
#include <chrono>
#include <cstdint>
#include <cstring>
#include <deque>
#include <future>
#include <vector>
#include <zlib.h>
template <class Place> class Rewind6 {	// Place: what the player's program itself has to know about a moment
	static constexpr size_t kMost = 900, kRoom = 256u << 20, kPage = 4096, kWord = 8;
	struct Older { std::vector<unsigned char> what; size_t whole = 0; Place place{}; };
	std::vector<unsigned char> top, next; Place topPlace{}; bool has = false; std::deque<Older> older; size_t room = 0;
	std::future<Older> work;
	static Older pack(const std::vector<unsigned char> &now, const std::vector<unsigned char> &was) {	// what turns now into was
		std::vector<unsigned char> all; const size_t size = now.size() & ~(kPage - 1);
		const auto put = [&](const void *p, size_t n) { all.insert(all.end(), (const unsigned char *)p, (const unsigned char *)p + n); };
		for (size_t at = 0; at < size; at += kPage) {
			if (!memcmp(&now[at], &was[at], kPage)) continue;
			for (size_t i = at; i < at + kPage;) {
				if (!memcmp(&now[i], &was[i], kWord)) { i += kWord; continue; }
				size_t e = i + kWord; while (e < at + kPage && memcmp(&now[e], &was[e], kWord)) e += kWord;
				const uint32_t head[2] = {(uint32_t)i, (uint32_t)(e - i)}; put(head, 8); put(&was[i], e - i); i = e;
			}
		}
		const uint32_t head[2] = {(uint32_t)size, (uint32_t)(now.size() - size)}; put(head, 8); put(was.data() + size, now.size() - size);
		Older o; o.whole = all.size(); uLongf n = compressBound((uLong)all.size()); o.what.resize(n);
		if (compress2(o.what.data(), &n, all.data(), (uLong)all.size(), 1) != Z_OK) n = 0;
		o.what.resize(n); o.what.shrink_to_fit(); return o;
	}
	void collect() {	// what the thread has made
		if (!work.valid()) return;
		Older o = work.get(); if (o.what.empty()) { older.clear(); room = 0; return; }	// (it couldn't: nothing before this one)
		room += o.what.size(); older.push_back(std::move(o));
		while (older.size() > kMost || room > kRoom) room -= older.front().what.size(), older.pop_front();
	}
public:
	~Rewind6() { if (work.valid()) work.wait(); }
	bool Begun() const { return has; }
	size_t Bytes() const { return room; }
	size_t Moments() const { return older.size(); }
	void Forget() { if (work.valid()) work.wait(), work = {}; older.clear(); room = 0; has = false; top = {}; next = {}; }
	// A moment of the game as it is now. put(to, size): the core's own way
	template <class Put> void Take(size_t size, const Place &place, Put put) {
		if (work.valid() && work.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;	// (a whole new place: the next one then)
		collect();
		if (next.size() != size) next.assign(size, 0);
		if (!put(next.data(), size)) return;
		if (!has || top.size() != size) { older.clear(); room = 0; top.swap(next); topPlace = place; has = true; return; }
		top.swap(next); const Place before = topPlace; topPlace = place;
		work = std::async(std::launch::async, [this, before] { Older o = pack(top, next); o.place = before; return o; });
	}
	// The newest moment (first), or the one before it: the game is that one again. Null: there is none before
	template <class Get> const Place *Back(bool first, Get get) {
		if (!has) return nullptr;
		collect(); bool went = first;
		if (!first && !older.empty()) {
			Older o = std::move(older.back()); older.pop_back(); room -= o.what.size();
			std::vector<unsigned char> all(o.whole); uLongf n = (uLongf)o.whole;
			if (uncompress(all.data(), &n, o.what.data(), (uLong)o.what.size()) != Z_OK || n != o.whole) { older.clear(); room = 0; }
			else {
				for (size_t p = 0; p + 8 <= all.size();) {
					uint32_t head[2]; memcpy(head, &all[p], 8); p += 8;
					if (head[1] > all.size() - p || head[0] + (size_t)head[1] > top.size()) break;
					memcpy(top.data() + head[0], all.data() + p, head[1]); p += head[1];
				}
				topPlace = o.place; went = true;
			}
		}
		return get(top.data(), top.size()) && went ? &topPlace : nullptr;
	}
};
