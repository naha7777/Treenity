#pragma once // pour compiler 1 seule fois

#include <string>
#include <cstdint>


class Subscriber {

    private:
        std::string     id;
        std::string     topic_name;
        std::int32_t    offset;
        std::string     prefix;
        std::string     ipc_path;
        bool            connected;

    public:
        // Builder (for the first subscribe)
        Subscriber(const std::string&   id,
             const std::string&   topic_name,
             const std::string&   ipc_path,
             const std::string&   prefix = "",
             std::int32_t         offset = 0);

        // Life Cycle (Connection and Disconnection)
        void disconnect();
        void reconnect(const        std::string&    new_topic,
                       const        std::string&    new_ipc,
                       const        std::string&    new_prefix,
                       bool                         has_custom_offset,
                       std::int32_t                 custom_offset = 0);

        //  Update the offset after acknowledgment (N + 1)
        void commitOffset(std::int32_t next_offset);

        // Getters (const = ensures that the Client is not modified)
        const std::string&  getId()         const;
        const std::string&  getTopicName()  const;
        std::int32_t        getOffset()     const;
        const std::string&  getPrefix()     const;
        const std::string&  getIpcPath()    const;
        bool                isConnected()   const;

        // Serialization for the “info” command
        std::string         toJson()        const;
 };