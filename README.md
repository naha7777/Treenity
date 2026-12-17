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

```bash
make          # builds both ./server and ./client
make server   # builds ./server only
make client   # builds ./client only
make test     # builds and runs unit tests (./unit_tests)
make clean    # removes object files, dependency files and executables
make re       # clean, then rebuild everything
```

The code is compiled with `-std=c++17 -Wall -Wextra -Werror -pthread -Iinclude -MMD -MP` and linked with `-lrt`.

### Execution

Start the server in a first terminal and keep it running:

```bash
./server
```

It prints its IPC identifier on the standard output (for example `/queue_12345`). The identifier contains the PID of the server, so it is different each time the server is started.

In a second terminal, pass this identifier to `./client`:

```bash
# Topic management
./client <ipc_identifier> create <topic_name>
./client <ipc_identifier> list

# Publishing messages (reads lines formatted as key:body from stdin)
printf "user.login:alice\norder.paid:99\n" | ./client <ipc_identifier> produce <topic_name>

# Publishing raw binary messages ([4-byte key_size][key][4-byte value_size][value])
./client <ipc_identifier> produce <topic_name> --raw

# Subscribing to a topic (streams matching messages until Ctrl+C or server shutdown)
./client <ipc_identifier> subscribe <topic_name> <subscriber_name> [--prefix <prefix>] [--offset <offset>] [--raw]

# Inspecting subscriber metadata (topic, committed offset, prefix, consumer queue)
./client <ipc_identifier> info <subscriber_name>
```

#### Client exit codes

| Code | Meaning |
| ---- | ------- |
| `0` | Success, or clean consumer exit on `SIGINT`/`SIGTERM` or server shutdown |
| `1` | Invalid CLI arguments, invalid names/offsets, or local system error |
| `2` | Server-side error (unknown topic, duplicate topic/subscriber name, malformed payload) |
| `3` | Request timeout (`REPLY_WAIT_SEC`) or unreachable/dead server |

Stop the server with `Ctrl+C` (`SIGINT`) or `SIGTERM`: it notifies connected consumers with `SHUTDOWN`, waits up to `SHUTDOWN_WAIT_SEC` seconds for final acknowledgements, and unlinks its message queue before exiting.

### Demo with `aquarium` and `fish`

Two helper programs provided with the subject let you test the whole system visually. They do not talk to the server directly: they run our `./client` as a subprocess.

- `aquarium` runs `./client ... subscribe ...` and draws every message it receives as a fish (consumer side).
- `fish` runs `./client ... produce ...` and publishes random fish events (producer side).

`aquarium` is a graphical program: it needs a display (on a machine without one, prefix it with `xvfb-run -a`).

```bash
aquarium <client_path> <ipc_identifier> <topic> <client_name> [-p <prefix>] [-o <offset>]
fish     <client_path> <ipc_identifier> <topic> [--species <name>] [--min-delay <ms>] [--max-delay <ms>] [--seed <n>]
```

| Option | Program | Description |
| ------ | ------- | ----------- |
| `-p`, `--prefix` | `aquarium` | Only display messages whose key starts with this prefix |
| `-o`, `--offset` | `aquarium` | Start reading at this offset (default `-1`: resume from the committed offset, or `0` for a new consumer) |
| `--species` | `fish` | Fish species to produce (random if not specified) |
| `--min-delay` / `--max-delay` | `fish` | Bounds of the delay between two events, in milliseconds (defaults `250` / `1200`) |
| `--seed` | `fish` | Random seed, for a reproducible stream of events |

Step by step (one terminal per command):

```bash
# 1. Build and start the server, note the printed IPC identifier
make
./server                      # prints e.g. /queue_12345

# 2. Create the topic
./client /queue_12345 create aquarium

# 3. Start the aquarium (consumer)
./aquarium ./client /queue_12345 aquarium tank0

# 4. Start the fish (producer)
./fish ./client /queue_12345 aquarium
```

Things worth trying:

- **Several producers**: run `./fish` in two or three terminals at once.
- **Prefix filtering**: start a second aquarium with another name and a prefix, `./aquarium ./client /queue_12345 aquarium tank1 -p <prefix>`, and check that it only shows the matching fish.
- **Replay**: `-o 0` replays the whole topic from the beginning.
- **Resume**: close an aquarium, let `fish` keep producing, then restart it with the same `client_name` and no `-o`: it continues from its committed offset.
- **Duplicate name**: two aquariums with the same `client_name` at the same time must fail (exit code `2`).
- **Reproducibility**: `./fish ... --seed 42 --min-delay 50 --max-delay 200` gives a fast, repeatable stream.
- **Shutdown**: stop the server with `Ctrl+C` while an aquarium is running: the consumer must exit cleanly (code `0`) and not hang.

`client_path` must be a path to the executable (`./client`, not `client`).


## Architecture

### Source layout

| File | Role |
| ---- | ---- |
| `src/main_server.cpp` | Entry point of `./server`: installs `SIGINT`/`SIGTERM` handlers, creates `Server`, and starts it |
| `src/server.cpp`, `include/server.hpp` | `Server` class: main queue, receive loop, command dispatch, and graceful consumer shutdown |
| `src/topic.cpp`, `include/topic.hpp` | `Topic` class: per-topic worker thread, message log (`Message {key, value}`), and wire framing |
| `src/subscriber.cpp`, `include/subscriber.hpp` | `Subscriber` class: metadata the server keeps for a consumer |
| `src/hashmap.cpp`, `include/hashmap.hpp` | Hand-written separate-chaining hashmap indexing subscribers by name |
| `src/prefix_tree.cpp`, `include/prefix_tree.hpp` | 256-way byte trie matching message keys against subscribed prefixes |
| `src/main_client.cpp` | Entry point of `./client`: parses CLI subcommands and options |
| `src/client.cpp`, `include/client.hpp` | `Client` class: request/reply exchanges, `produce`, `subscribe`, `ACK`, and `DISCONNECT` |
| `include/protocol.hpp` | Shared protocol constants (`QUEUE_MAXMSG`, `QUEUE_MSGSIZE`, `MAX_KEY_BODY`, `SHUTDOWN_SENTINEL`) |
| `src/utils.cpp`, `include/utils.hpp` | String helpers, `parseInt32`, validation, and reply helper shared by server and client |

### Server loop

The server creates its main message queue (permissions `0600`, so only the owner can use it), then loops on `mq_timedreceive` with a timeout of one second. Each message received is dispatched according to its command prefix. The timeout makes sure the loop checks the `running` flag regularly, even if a signal arrives just before the program starts waiting.

On `SIGINT` or `SIGTERM`, a handler sets `running` to `0` (the handlers are installed with `sigaction`, without `SA_RESTART`). The loop then ends, `shutdownConsumers` notifies active subscribers and drains final `ACK`/`DISCONNECT` messages, and the main queue is closed and unlinked before exiting.

### Threading model per topic

Each `Topic` owns a dedicated `std::thread` (`worker`) running `processLoop()`, fed by an internal FIFO task queue (`std::queue<std::function<void()>>`).

- **Non-blocking dispatch**: when the server receives `PRODUCE`, `PRODUCE_RAW`, or `SUBSCRIBE`, it pushes a task onto the target topic's queue (`enqueueMessage` or `enqueueSubscribe`) and immediately returns to `mq_timedreceive`.
- **Sequential per-topic ordering**: all backlog replays and live deliveries for a given topic execute sequentially on that topic's worker thread, guaranteeing monotonically increasing offsets and consistent delivery order without cross-topic blocking.
- **Clean teardown**: when a `Topic` is destroyed, `stop_requested` is set, the condition variable is notified, and `worker.join()` drains remaining tasks before exit.

### Synchronization strategy

Shared state is protected by fine-grained mutexes to avoid contention between topics and the main receive loop:

- **`Server::topics_mtx`**: protects the server's list of `Topic` instances during topic lookup, creation, and listing (`getTopic`, `addTopic`, `listTopic`).
- **`Server::clients_mtx`**: protects the `Hashmap` of `Subscriber` objects shared between the main server thread (handling `INFO`, `ACK`, `DISCONNECT`, and shutdown) and topic worker threads (looking up consumer IPC paths during delivery).
- **`Topic::mtx` & `Topic::cv`**: each topic has its own mutex and condition variable guarding its task queue, message vector (`content`), and `PrefixTree` (`consumers`).
- **Bounded delivery outside locks**: `Topic::sendWire` opens and writes to consumer queues using timed sends (`mq_timedsend`) with retries rather than blocking indefinitely; if a consumer queue stays full or unresponsive, the consumer is dropped from the `PrefixTree` while preserving its last committed offset in the hashmap.


## IPC Choice

The project uses **POSIX message queues** (`<mqueue.h>`: `mq_open`, `mq_send`, `mq_timedsend`, `mq_timedreceive`, `mq_close`, `mq_unlink`).

### Why POSIX message queues

- **Message boundaries**: unlike pipes or sockets, POSIX message queues preserve discrete message framing natively up to `QUEUE_MSGSIZE` (`2048` bytes), avoiding manual stream reassembly for control commands.
- **Timed and signal-safe waits**: `mq_timedreceive` and `mq_timedsend` natively support timeouts (`REPLY_WAIT_SEC = 5`s) and interrupt cleanly on `SIGINT`/`SIGTERM`, preventing deadlocks when a peer hangs or exits unexpectedly.
- **Independent process discovery**: named queues (`/queue_<pid>`) allow unrelated processes (`./server` and multiple CLI invocations of `./client`) to communicate without sharing a parent process, while mode `0600` restricts access to the current user.
- **Trade-offs**: queues are unidirectional and bounded by kernel limits (`QUEUE_MAXMSG = 10`, `/proc/sys/fs/mqueue/*`), which requires separate reply and consumer queues as well as explicit `mq_unlink` cleanup.

### Bidirectional communication

A message queue is one-way, so every request uses two queues:

1. The server owns the main queue `/queue_<server pid>`. The PID makes the name unique, so several servers can run side by side.
2. For each request, the client creates a temporary reply queue named `/queue_<client pid>`.
3. The client sends its request on the main queue, with the name of its reply queue appended after the last `:` (for example `CREATE:<topic_name>:/queue_<client pid>`).
4. The server reads the name of the reply queue after the last `:`, opens that queue in write-only mode, sends its answer and closes it.
5. The client reads the answer on its reply queue, then closes and unlinks it.

### Consumer channel

Subscribed consumers receive messages over a dedicated push channel so control requests and streaming deliveries do not interfere:

1. Before sending `SUBSCRIBE`, the client creates `/queue_<client pid>_sub` (`0600`) and includes this path in its subscription request.
2. The topic's worker thread replays matching messages starting from `start_offset` (either `--offset` or the subscriber's stored offset), then pushes new matching messages as `<offset>:<key_size>:<key><value>` (allowing keys containing `:` and binary `--raw` values containing `'\0'`).
3. After printing each message, the client sends an asynchronous `ACK:<client_id>:<next_offset>` to the server's main queue so the server updates the subscriber's committed offset.
4. When the consumer exits on `SIGINT`/`SIGTERM`, it sends `DISCONNECT:<client_id>` so the server removes it from the topic's `PrefixTree` while keeping its offset in the hashmap, and unlinks `/queue_<client pid>_sub`. If the server stops first, it sends `SHUTDOWN` on every active consumer queue so clients exit cleanly with code `0`.


## Team and organization

### Work distribution

The list below comes from the commit history (`git log`). It shows where each person committed the most, not an exclusive ownership: several people touched shared files such as the `Makefile` or `server.cpp`.

- **anacharp**: project setup (first `Makefile`, `commit-msg` hook, `gitinette`, `.gitignore`, first README), the hashmap (chaining implementation, `const` lookup, move of the clients from a `std::vector` to the hashmap), the `info` command on the client side, and the split of `topic` and `utils` into header and source files.
- **frrenaux**: unit-test setup (Google Test, `test` target of the `Makefile`), `SIGTERM` handling in the server and the client, the move from blocking `mq_receive` to `mq_timedreceive`, the first declaration of the hashmap files, the `Subscriber` class, and the split of the server into `server.hpp`, `server.cpp`, and `main_server.cpp`.
- **tcolson**: the client-to-server exchange (the `Client` class, reply queue, dispatcher, error handling), the `create`, `list`, and `produce` commands on the client side, the matching handlers on the server side (command parsing, topic creation, duplicate detection, topic listing), and the prefix helper functions in `utils`.

### Workflow

The team works with Git on feature branches named `<type>/<name>` (for example `feat/hashmap`), merged into `main` with merge commits (`--no-ff`). Commit messages follow the convention described in the [Git](#git) section, checked by the `commit-msg` hook and by `gitinette`.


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

```text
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
| `feat` | add a visible feature | `feat(hashmap): add chaining collision resolution` | Does the program do anything new? |
| `fix` | fix a bug | `fix(client): exit with code 2 when topic is missing` | Am I correcting a behavior that was wrong? |
| `refactor` | restructure the code without changing its behavior | `refactor(server): extract request dispatch into its own class` | Does the behavior remain the same, but the code is better organized? |
| `test` | add or modify tests | `test(trie): cover empty prefix and exact match` | Do I only work on tests? |
| `docs` | modify documentation (README, comments) | `docs(readme): describe IPC choice` | Do I only work with documentation? |
| `style` | change only formatting (spaces, indentation, include order) | `style: fix indentation in topic.cpp` | Does only the formatting change? |
| `perf` | improve performance | `perf(trie): avoid string copies during lookup` | Does the program run faster or consume less? |
| `build` | modify the build system or dependencies | `build: add -pthread to CXXFLAGS` | Is it the Makefile or a dependency? |
| `ci` | work on continuous integration (GitHub Actions, etc.) | `ci: run make test on push` | Is it CI configuration? |
| `chore` | maintenance task that doesn't fit into any other category | `chore: add .gitignore` | Otherwise |
| `revert` | undo a previous commit | `revert: remove topic persistence` | Should I undo a commit? |

A hook in `.githooks/commit-msg` rejects improper messages at commit time, using the same rules as `gitinette`.
Each person activates it once on their clone:

```bash
chmod +x .githooks/commit-msg && git config core.hooksPath .githooks
```

Everyone works on `<type>/<name>` branches, with `./gitinette` executed before each merge.
A branch `feat/hashmap` has commits starting with `feat(hashmap): `.
The scope `feat(scope)` is optional but useful; it contains no spaces or capital letters.
The summary is a single line, non-empty, without a trailing period, written in the imperative mood (`add`, not `added`).


## Testing

The unit tests use **Google Test** whose sources are included in the repository (`googletest/`). They cover the prefix tree (`src/prefix_tree.cpp`) and are in `tests/test_prefix.cpp`.

Build and run them with:

```bash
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

AI tools were used during development as a learning and productivity aid for:

- Reviewing POSIX message queue edge cases (`mq_timedreceive`, `mq_timedsend`, signal interruption with `EINTR`, and queue cleanup).
- Discussing thread synchronization boundaries and lock granularity across `Server` and `Topic` workers.
- Formatting Git commit messages to comply with Conventional Commits and structuring this `README.md`.

All data structures, protocol logic, C++ implementation, and tests were designed, written, and verified by the team.
