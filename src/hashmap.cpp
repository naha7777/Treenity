/*
    /===========================================\
    |				   Include				    |
    \===========================================/
*/

#include "hashmap.hpp"

/*
    /===========================================\
    |				  Function				    |
    \===========================================/
*/

Hashmap::Hashmap(size_t initialBuckets) : buckets(initialBuckets == 0 ? 1 : initialBuckets, nullptr), count(0) {
	// creates an array of N pointers, all set to nullptr (empty buckets)
}

Hashmap::~Hashmap() {
	clear();
}

void Hashmap::clear() {
	for (size_t i = 0; i < buckets.size(); i++) {
		Node* cur = buckets[i];
		while (cur != nullptr) {
			// save the next node before destroying the current node
			Node* next = cur->next;
			delete cur;
			cur = next;
		}
		buckets[i] = nullptr;
	}
	count = 0;
}

size_t Hashmap::hash(const std::string& key) {
	// djb2 initial value
	size_t h = 5381;
	for (size_t i = 0; i < key.size(); i++) {
		// h * 33 + c : the result depends on all the characters and their order
		h = h * 33 + static_cast<unsigned char>(key[i]);
	}
	return h;
}

size_t Hashmap::indexFor(const std::string& key) const {
	return hash(key) % buckets.size();
}

void Hashmap::rehash() {
	// new array twice as large with empty buckets.
	// It is built FIRST: if the allocation fails (exception),
	// the map is untouched.
	std::vector<Node*> bigger(buckets.size() * 2, nullptr);

	for (std::size_t i = 0; i < buckets.size(); i++) {
		Node* cur = buckets[i];
		while (cur != nullptr) {
			// save the next node
			Node* next = cur->next;
			// bucket number in the new array
			std::size_t idx = hash(cur->key) % bigger.size();
			// we insert at the beginning of the new bucket
			cur->next = bigger[idx];
			bigger[idx] = cur;
			cur = next;
		}
	}
	// the old array is dropped, the new one takes its place
	buckets.swap(bigger);
	// We have moved the nodes without creating or destroying any:
	// the Subscriber* already given by find() stay valid after a rehash.
}

bool Hashmap::insert(const Subscriber& subscriber) {
	// the key IS the id of the subscriber
	const std::string& key = subscriber.getId();

	// if a key is already present, we don't overwrite
	if (find(key) != nullptr) {
		return false;
	}
	// if there is too many nodes on the bucket, we rehash
	if ((count + 1) * 4 > buckets.size() * 3) {
		rehash();
	}
	std::size_t idx = indexFor(key);
	Node* node = new Node(key, subscriber);
	// the new node points to the old bucket head...
	node->next = buckets[idx];
	// and become the new bucket head
	buckets[idx] = node;
	count++;
	return true;
}

Subscriber* Hashmap::find(const std::string& key) {
	Node* cur = buckets[indexFor(key)];
	while (cur != nullptr) {
		// we compare the keys because a bucket can have several keys
		if (cur->key == key) {
			return &cur->value;
		}
		cur = cur->next;
	}
	return nullptr;
}

const Subscriber* Hashmap::find(const std::string& key) const {
	// same walk as the non-const find, but with const pointers
	const Node* cur = buckets[indexFor(key)];
	while (cur != nullptr) {
		if (cur->key == key) {
			return &cur->value;
		}
		cur = cur->next;
	}
	return nullptr;
}

bool Hashmap::erase(const std::string& key) {
	// `link` points to the current node pointer : buckets[idx]
	Node** link = &buckets[indexFor(key)];
	while (*link != nullptr) {
		if ((*link)->key == key) {
			Node* victim = *link;
			// the previous node go after the deleted node
			*link = victim->next;
			delete victim;
			count--;
			return true;
		}
		link = &(*link)->next;
	}
	return false;
}
sub
