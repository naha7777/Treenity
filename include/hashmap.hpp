#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "subscriber.hpp"

class Hashmap {
	private:
		// nodes for buckets
		struct Node {
			std::string key;
			Subscriber  value;
			Node*       next;
			Node(const std::string& k, const Subscriber& v) : key(k), value(v), next(nullptr) {}
		};

		// buckets[i] = first bucket node i (nullptr = empty bucket)
		std::vector<Node*>  buckets;
		// total number of items stored
		std::size_t         count;

		// Algo djb2 : transform a text into a number
		static std::size_t hash(const std::string& key);

		// Bucket number where a key is stored
		std::size_t indexFor(const std::string& key) const;

		// Enlarge the board (x2) and reposition all the nodes
		void rehash();

		// Delete all nodes (used by the destructor)
		void clear();

	public:
		// initialize 16 buckets to start, if there is too many clients, we call
		// rehash function to have more buckets
		explicit Hashmap(std::size_t initialBuckets = 16);
		~Hashmap();

		// protection to avoid double free
		Hashmap(const Hashmap&) = delete;
		Hashmap& operator=(const Hashmap&) = delete;

		// return false if the key already exist
		bool 			insert(const Subscriber& subscriber);
		// return NULL if missing
		Subscriber* find(const std::string& key);
		// same lookup for a const Hashmap: the Subscriber cannot be modified
		const Subscriber* find(const std::string& key) const;
		// return false if missing
		bool             erase(const std::string& key);
		std::size_t      size() const { return count; }
		// test the rehash
		std::size_t      bucketCount() const { return buckets.size(); }

		// Calls function(Subscriber&) for every stored Subscriber (no particular order).
		// The function must not insert or erase subscribers.
		// (A template must live in the header.)
		template <typename Function>
		void forEach(Function function) {
			for (std::size_t i = 0; i < buckets.size(); i++) {
				for (Node* cur = buckets[i]; cur != nullptr; cur = cur->next) {
					function(cur->value);
				}
			}
		}
		template <typename Function>
		void forEach(Function function) const {
			for (std::size_t i = 0; i < buckets.size(); i++) {
				for (const Node* cur = buckets[i]; cur != nullptr; cur = cur->next) {
					function(cur->value);
				}
			}
		}
};
