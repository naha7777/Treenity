_This project has been created as part of the 42 curriculum by anacharp, frrenaux and tcolson._

# Treenity

## Description

Treenity is a message queue system inspired by Apache Kafka, written in C++17. A server manages **topics** and stores their messages in memory. A single client executable is used to manage topics, to produce messages and to consume them.

A message is made of a key, a value and an offset: the key and the value are chosen by the client, the offset is an incrementing 32-bit integer maintained by the server for each topic. Consumers can subscribe to a topic, filter the messages by key prefix, and resume from the offset they last committed.

Programs communicate with each other through inter-process communication (see [IPC Choice](#ipc-choice)).


## Instructions

### Requirements

- Linux (POSIX message queues are used)
- `g++` with C++17 support
- `make`

### Compilation

```
make          # builds both ./server and ./client
make server   # builds ./server only
make client   # builds ./client only
make clean    # removes the object files and the executables
make re       # clean, then rebuild everything
```

The code is compiled with `-std=c++17 -Wall -Wextra -Werror -pthread` and linked with `-lrt`.

### Execution

Start the server in a first terminal and keep it running:

```
./server
```

It prints its IPC identifier on the standard output (for example `/queue_12345`). The identifier contains the PID of the server, so it is different each time the server is started.

In a second terminal, give this identifier to the client:

```
./client <ipc_identifier> create <topic_name>   # prints "topic created"
./client <ipc_identifier> list                  # prints the existing topics
```

Stop the server with `Ctrl+C` (SIGINT) or with SIGTERM: it removes its message queue before exiting.

<!-- TODO: document produce, subscribe and info once they are implemented and tested. -->


## Architecture

### Source layout

| File | Role |
| ---- | ---- |
| `src/main_server.cpp` | Entry point of `./server`: installs the SIGINT/SIGTERM handlers, creates the `Server` and starts it |
| `src/server.cpp`, `include/server.hpp` | `Server` class: main queue, receive loop, command dispatch |
| `src/topic.cpp`, `include/topic.hpp` | `Topic` class: a named topic and its messages |
| `src/subscriber.cpp`, `include/subscriber.hpp` | `Subscriber` class: the metadata the server keeps for a consumer |
| `src/hashmap.cpp`, `include/hashmap.hpp` | Hand-written hashmap indexing the subscribers |
| `src/client.cpp` | Entry point of `./client` (all the subcommands) |
| `src/utils.cpp`, `include/utils.hpp` | String helpers shared by the server and the client |

### Server loop

The server creates its main message queue (permissions `0600`, so only the owner can use it), then loops on `mq_timedreceive` with a timeout of one second. Each message received is dispatched according to its command prefix. The timeout makes sure the loop checks the `running` flag regularly, even if a signal arrives just before the program starts waiting.

On SIGINT or SIGTERM, a handler sets `running` to `0` (the handlers are installed with `sigaction`, without `SA_RESTART`). The loop then ends, the main queue is closed and unlinked, and the program exits.

### Threading model per topic

<!-- TODO: describe the thread/routine model used for each topic. -->

### Synchronization strategy

<!-- TODO: describe how the shared state is protected. -->

## IPC Choice

The project uses **POSIX message queues** (`<mqueue.h>`: `mq_open`, `mq_send`, `mq_timedreceive`, `mq_close`, `mq_unlink`).

### Why POSIX message queues

<!-- TODO: justify the choice (advantages, limitations, use cases) in your own words. -->

### Bidirectional communication

A message queue is one-way, so every request uses two queues:

1. The server owns the main queue `/queue_<server pid>`. The PID makes the name unique, so several servers can run side by side.
2. For each request, the client creates a temporary reply queue named `/queue_<client pid>`.
3. The client sends its request on the main queue, with the name of its reply queue appended after the last `:` (for example `CREATE:<topic_name>:/queue_<client pid>`).
4. The server reads the name of the reply queue after the last `:`, opens that queue in write-only mode, sends its answer and closes it.
5. The client reads the answer on its reply queue, then closes and unlinks it.

### Consumer channel

<!-- TODO: describe the dedicated queue used to deliver messages to a subscribed consumer. -->

## Team and organization

### Work distribution

The list below comes from the commit history (`git log`). It shows where each person committed the most, not an exclusive ownership: several people touched shared files such as the `Makefile` or `server.cpp`.

- **anacharp**: project setup (first `Makefile`, `commit-msg` hook, `gitinette`, `.gitignore`, first README), the hashmap (chaining implementation, `const` lookup, move of the clients from a `std::vector` to the hashmap), the commands `info` on the client side,. Also the split of `topic` and `utils` into header and source files.
- **frrenaux**: unit-test setup (googletest, `test` target of the `Makefile`), SIGTERM handling in the server and the client, the move from a blocking `mq_receive` to `mq_timedreceive`, the first declaration of the hashmap files, the `Subscriber` class, and the split of the server into `server.hpp`, `server.cpp` and `main_server.cpp`.
- **tcolson**: the client-to-server exchange (the `send` function, the reply queue, the dispatcher, error handling), the commands `create`, `list` and `produce` on the client side, the matching handlers on the server side (command parsing, topic creation, duplicate detection, topic listing), and the prefix helper functions in `utils`.

### Workflow

The team works with Git on feature branches named `<type>/<name>` (for example `feat/hashmap`), merged into `main` with merge commits. Commit messages follow the convention described in the [Git](#git) section, checked by the `commit-msg` hook and by `gitinette`.

## Data Structures

### Client metadata hashmap

The server indexes the subscribers with a hashmap written for this project (no `std::unordered_map` or `std::map`). The key is the subscriber id.

- **Storage**: a `std::vector` of buckets. Each bucket is the head of a singly linked list of nodes (key, `Subscriber`, pointer to the next node).
- **Collision resolution**: separate chaining. Keys that land in the same bucket are in the same linked list, so `find` and `erase` compare the keys while walking this list.
- **Hash function**: djb2 (`h = 5381`, then `h = h * 33 + c` for each character). The bucket index is `hash % number_of_buckets`.
- **Growth**: the map starts with 16 buckets. When an insertion would bring the load factor above 0.75, the bucket array is doubled and the nodes are moved to their new bucket.
- **Pointer stability**: a rehash moves the existing nodes without allocating or freeing any, so a `Subscriber*` returned by `find` stays valid after a rehash.
- **Safety**: copying a `Hashmap` is deleted, because two copies would free the same nodes. The destructor frees all the nodes.
- **Operations**: `insert` (refuses a key that already exists), `find`, `erase`, `size`.

### Prefix matching

Consumers can subscribe with a key prefix, and the server must quickly find which consumers a message goes to. We use a **prefix tree (trie)**, implemented in `src/prefix_tree.cpp`.

Each letter of a prefix is one step down the tree, and a consumer is stored on the node where its prefix ends. Prefixes that start the same way share the same beginning of path.

```
(root) ─ u ─ s ─ e ─ r [c1] ─ . ─ c ─ r ─ e ─ a ─ t ─ e [c2]
       └ a ─ d ─ m ─ i ─ n [c3]
```

*Here `c1` subscribed with the prefix `user`, `c2` with `user.create` and `c3` with `admin`.*

- **Lookup**: to find the consumers of a message, we walk down the tree following the letters of the message key and collect the consumers of every node we cross. A prefix matches a key exactly when it is the beginning of that key, so the consumers found on the way are the right ones. The cost depends on the length of the key, not on the number of consumers.
- **Empty prefix**: consumers with an empty prefix receive every message. They are kept in a separate list, outside the tree, and are added directly to the result without any traversal.
- **Several consumers**: many consumers can share the same prefix, and prefixes can be nested (`user` and `user.create`): a message with the key `user.create` is delivered to both.
- **Storage**: each node has an array of 256 child pointers (one per possible byte), so keys with any byte value, including binary keys sent with `--raw`, are handled and a child is reached in constant time. The trade-off is memory: about 2 KB per node. The number of nodes is bounded by the total length of the registered prefixes, which we considered acceptable.
- **Removal**: when a consumer unsubscribes or changes its prefix, it is removed and the nodes that no longer lead to any consumer are freed, so the tree does not keep growing.
- **Thread safety**: the class is not thread-safe, so the code that uses it must protect it with its own synchronization.

The tree stores consumer names (`std::string`) rather than `Subscriber` objects, which lets it be tested on its own.

Why a trie: the subject asks for an efficient filter. Testing the prefix of every consumer for every message would cost as much as the number of consumers each time, whereas the trie only walks along the key.

## Git

| Type | To use when... | Example | Question |
| ---- | -------------- | ------- | -------- |
| `feat`| add a visible feature | `feat(hashmap): add chaining collision resolution` | Does the program do anything new? |
| `fix` | fix bug | `fix(client): exit with code 2 when topic is missing` | Am I correcting a behavior that was wrong? |
| `refactor` | restructure the code without changing its behavior | `refactor(server): extract request dispatch into its own class` | Does the behavior remain the same, but the code is better organized? |
| `test` | add or modify tests | `test(trie): cover empty prefix and exact match` | Do I only work on tests? |
| `docs` | modifying the documentation (README, comments) | `docs(readme): describe IPC choice` | Do I only work with documentation? |
| `style` | change only the formatting (spaces, indentation, order of includes) | `style: fix indentation in topic.cpp` | Does only the formatting change? |
| `perf` | improve performance | `perf(trie): avoid string copies during lookup` | Does the program run faster or consume less? |
| `build` | modifying the build system or dependencies | `build: add -pthread to CXXFLAGS` | Is it the Makefile or a dependency? |
| `ci` | working with continuous integration (GitHub Actions, etc.) | `ci: run make test on push` |
| `chore` | maintenance task that doesn't fit into any other category | `chore: add .gitignore` | else |
| `revert` | you undo a previous commit | `revert: remove topic persistence` | Should I undo a commit? |

A hook in `.githooks/commit-msg` rejects improper messages at the commit stage, using the same rules as gitinette.\
Each person activates it once on their clone: `​​chmod +x .githooks/commit-msg && git config core.hooksPath .githooks`.\
Everyone works on feat/... branches, with `python3 gitinette --repo .` executed upon each merge.\
A branch `feat/hashmap` has commits starting with `feat(hashmap): `.\
The scope `feat(scope)` is optional but useful; it contains no spaces or capital letters.\
The resum is a one line resum, not empty, without final point and in the imperative mood ; `add`, not `added`.

## Testing

The unit tests use **Google Test** whose sources are included in the repository (`googletest/`). They cover the prefix tree (`src/prefix_tree.cpp`) and are in `tests/test_prefix.cpp`.

Build and run them with:

```
make test
```

This compiles Google Test, the test file and `src/prefix_tree.cpp` into an executable named `unit_tests`, then runs it. The program prints one line per test and ends with `[  PASSED  ]` when everything succeeds. It exits with a non-zero code if a test fails.

The tests follow the categories of the subject:

- **Basic prefix matching**: exact match, partial match, no match, a key shorter than the prefix, a prefix that is not at the beginning of the key, case sensitivity.
- **Empty prefix**: an empty prefix receives all messages, alone or mixed with other prefixes.
- **Several consumers and nested prefixes**: consumers sharing a prefix, and prefixes like `user` and `user.create` matching the same key.
- **Data structure operations**: insertion (a duplicate is refused), removal (an unknown prefix or consumer returns `false`), freeing of unused nodes, re-insertion, changing a consumer's prefix.
- **Edge cases**: empty tree, one-character prefix, special characters and bytes above 127, binary key containing a `'\0'` byte, prefix of 1024 bytes.
- **Large scale**: 5000 distinct prefixes, and 2000 consumers on the same prefix.
- **Integration**: 300 consumers with pseudo-random prefixes (a small alphabet, so many prefixes overlap), a third of them removed, then 2000 random keys are matched. The result of the tree is compared with a simple filter that tests every prefix one by one.

## Resources

- [What is Apache Kafka (Red Hat)](https://www.redhat.com/fr/topics/integration/what-is-apache-kafka)
- [nlohmann json](https://github.com/nlohmann/json)
- [Google Test](https://github.com/google/googletest)
- [Trie (Prefix Tree)](https://coddy.tech/visualize/fr/data-structures/trie)
- [Sigaction](https://man7.org/linux/man-pages/man2/sigaction.2.html)
- [POSIX mq_attr](https://aws.github.io/amazon-freertos/202107.00/html2/posix/structmq__attr.html)
- [mq_getattr](https://man7.org/linux/man-pages/man3/mq_setattr.3.html)

### Use of AI

<!-- TODO: describe how AI was used (for which tasks and which parts of the project). -->
