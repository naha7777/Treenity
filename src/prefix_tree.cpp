/*
    /===========================================\
    |				   Include				    |
    \===========================================/
*/

#include "prefix_tree.hpp"
#include <algorithm>

/*
    /===========================================\
    |				  Function				    |
    \===========================================/
*/

bool PrefixTree::contains(const std::vector<std::string>& list, const std::string& consumer) {
	return std::find(list.begin(), list.end(), consumer) != list.end();
}

bool PrefixTree::eraseFrom(std::vector<std::string>& list, const std::string& consumer) {
	std::vector<std::string>::iterator it = std::find(list.begin(), list.end(), consumer);
	if (it == list.end()) {
		return false;
	}
	list.erase(it);
	return true;
}

bool PrefixTree::hasChildren(const Node* node) {
	for (int i = 0; i < 256; i++) {
		if (node->children[i] != nullptr) {
			return true;
		}
	}
	return false;
}

void PrefixTree::destroy(Node* node) {
	if (node == nullptr) {
		return;
	}
	// children first, then the node itself (otherwise we lose the pointers)
	for (int i = 0; i < 256; i++) {
		destroy(node->children[i]);
	}
	delete node;
}

PrefixTree::PrefixTree() : root(new Node()), count(0), nodes(1) {
	// the root represents the empty prefix: it never holds consumers
	// (empty-prefix consumers live in `wildcard`)
}

PrefixTree::~PrefixTree() {
	destroy(root);
}

bool PrefixTree::insert(const std::string& prefix, const std::string& consumer) {
	std::vector<std::string>* list;

	if (prefix.empty()) {
		// wildcard: no need to walk the tree
		list = &wildcard;
	} else {
		Node* cur = root;
		for (std::size_t i = 0; i < prefix.size(); i++) {
			// unsigned char: a byte >= 128 must not become a negative index
			unsigned char c = static_cast<unsigned char>(prefix[i]);
			if (cur->children[c] == nullptr) {
				// this letter is new on this path: create the node
				cur->children[c] = new Node();
				nodes++;
			}
			cur = cur->children[c];
		}
		// `cur` is the node where the prefix ends
		list = &cur->consumers;
	}

	// same consumer, same prefix: nothing to do. (If it is a duplicate, the path
	// already existed, so we did not create any useless node above.)
	if (contains(*list, consumer)) {
		return false;
	}
	list->push_back(consumer);
	count++;
	return true;
}

bool PrefixTree::remove(const std::string& prefix, const std::string& consumer) {
	if (prefix.empty()) {
		if (!eraseFrom(wildcard, consumer)) {
			return false;
		}
		count--;
		return true;
	}

	// Walk down and remember every node on the way: we will need to go back up.
	// path[i] = node reached after reading i letters (path[0] = root).
	std::vector<Node*> path;
	path.reserve(prefix.size() + 1);
	path.push_back(root);
	Node* cur = root;
	for (std::size_t i = 0; i < prefix.size(); i++) {
		cur = cur->children[static_cast<unsigned char>(prefix[i])];
		if (cur == nullptr) {
			return false;    // this prefix was never registered
		}
		path.push_back(cur);
	}

	if (!eraseFrom(cur->consumers, consumer)) {
		return false;
	}
	count--;

	// Clean up: from the end of the prefix going up, free every node that holds
	// no consumer and has no child (it leads nowhere). Stop at the first node that
	// is still useful; the root is never freed.
	for (std::size_t i = prefix.size(); i > 0; i--) {
		Node* node = path[i];
		if (!node->consumers.empty() || hasChildren(node)) {
			break;
		}
		// the parent forgets the node, then we free it
		path[i - 1]->children[static_cast<unsigned char>(prefix[i - 1])] = nullptr;
		delete node;
		nodes--;
	}
	return true;
}

std::vector<std::string> PrefixTree::match(const std::string& key) const {
	// the empty-prefix consumers always match
	std::vector<std::string> result = wildcard;

	const Node* cur = root;
	for (std::size_t i = 0; i < key.size(); i++) {
		cur = cur->children[static_cast<unsigned char>(key[i])];
		if (cur == nullptr) {
			break;    // no prefix continues this way: nothing more to find
		}
		// every consumer stored here has a prefix that is the beginning of the key
		result.insert(result.end(), cur->consumers.begin(), cur->consumers.end());
	}
	return result;
}
