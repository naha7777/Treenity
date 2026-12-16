#pragma once

#include <cstddef>

// Constants shared by the server and the client.
// Keeping them in one place avoids one side being changed without the other.

constexpr       long        QUEUE_MAXMSG     = 10; // max pending messages per queue

constexpr       long        QUEUE_MSGSIZE    = 2048; // max size of one message (1024 key+body + header)

constexpr       int         REPLY_WAIT_SEC   = 5; // client gives up after this (exit code 3)

constexpr       std::size_t MAX_KEY_BODY     = 1024; // subject: max size of key+body

// Sent by the server on every consumer channel when it stops.
// A real delivery always starts with a digit (the offset), so it cannot be
// confused.
constexpr const char*       SHUTDOWN_SENTINEL = "SHUTDOWN";

constexpr       int         SHUTDOWN_WAIT_SEC = 5; // subject VI.8: wait for the commits, then exit

constexpr       int         SEND_RETRIES      = 5; // essais d'1 s avant d'abandonner un consommateur