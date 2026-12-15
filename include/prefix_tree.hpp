#pragma once

#include <cstddef>
#include <string>
#include <vector>

class PrefixTree {
	private:
		struct Node {
			// One slot per possible byte (0..255). children[c] is the next node
			// when the next letter is c, or nullptr if no prefix goes that way.
			Node*						children[256];
			// Consumers whose prefix ENDS exactly on this node.
			std::vector<std::string>	consumers;
			// "children()" sets all 256 pointers to nullptr.
			Node() : children() {}
		};

		Node*						root;
		// Consumers with an empty prefix: they want everything, so they are not
		// stored in the tree, just in this list (the subject asks for it).
		std::vector<std::string>	wildcard;
		// Number of registrations (a consumer registered once = 1).
		std::size_t					count;
		// Number of nodes in the tree, root included (used by the tests to check
		// that useless nodes are freed).
		std::size_t					nodes;

		// Free a node and all its descendants.
		static void destroy(Node* node);
		// True if the node has at least one child.
		static bool hasChildren(const Node* node);
		// Remove consumer from list. Returns false if it was not there.
		static bool eraseFrom(std::vector<std::string>& list, const std::string& consumer);
		// True if consumer is already in list.
		static bool contains(const std::vector<std::string>& list, const std::string& consumer);

	public:
		PrefixTrie();
		~PrefixTrie();

		// The tree owns raw pointers: a copy would share the nodes and free them twice.
		PrefixTrie(const PrefixTrie&) = delete;
		PrefixTrie& operator=(const PrefixTrie&) = delete;

		// Register `consumer` for `prefix` (empty prefix = receives everything).
		// Returns false if this consumer is already registered with this prefix.
		bool insert(const std::string& prefix, const std::string& consumer);

		// Unregister `consumer` from `prefix`. Returns false if it was not registered.
		// Nodes that become useless are freed.
		bool remove(const std::string& prefix, const std::string& consumer);

		// All the consumers that must receive a message with this key:
		// the empty-prefix ones first, then the shorter prefixes before the longer.
		std::vector<std::string> match(const std::string& key) const;

		// Number of registrations.
		std::size_t size() const { return count; }
		// Number of nodes in the tree (root included). Useful for tests.
		std::size_t nodeCount() const { return nodes; }
};
