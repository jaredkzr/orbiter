// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [r19] A small least-recently-used cache by string key, holding at most a given number of values
// (the shape generator's results the kit model asks for on every Rewire: volumes, masses).

#ifndef __CREATOR_BOUNDEDCACHE_H
#define __CREATOR_BOUNDEDCACHE_H

#include <list>
#include <string>
#include <unordered_map>
#include <utility>

namespace creator {

	template <typename V>
	class BoundedCache {
	public:
		explicit BoundedCache (size_t capacity) : cap (capacity ? capacity : 1) {}
		/// the value of a key (nullptr: none), now the most recently used
		const V *Find (const std::string &key)
		{
			auto it = index.find (key);
			if (it == index.end ()) return nullptr;
			order.splice (order.begin (), order, it->second);
			return &it->second->second;
		}
		/// a value kept (the least recently used dropped beyond the capacity)
		const V &Put (const std::string &key, V value)
		{
			auto it = index.find (key);
			if (it != index.end ()) { it->second->second = std::move (value); order.splice (order.begin (), order, it->second); return it->second->second; }
			order.emplace_front (key, std::move (value));
			index[key] = order.begin ();
			while (order.size () > cap) { index.erase (order.back ().first); order.pop_back (); }
			return order.front ().second;
		}
		size_t Size () const { return order.size (); }
	private:
		size_t cap;
		std::list<std::pair<std::string, V>> order;
		std::unordered_map<std::string, typename std::list<std::pair<std::string, V>>::iterator> index;
	};

} // namespace creator

#endif // !__CREATOR_BOUNDEDCACHE_H
