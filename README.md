_This project has been created as part of the 42 curriculum by anacharp, frrenaux and tcolson._

# Treenity

## Description

## Instructions

## Architecture

## IPC Choice

## Data Structures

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

## Resources

[Kafka](https://www.redhat.com/fr/topics/integration/what-is-apache-kafka)
