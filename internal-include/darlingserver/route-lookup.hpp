/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 Lubos Dolezel */
#pragma once

#include <cstddef>
#include <cstdint>
#include <net/if.h>
#include <string>
#include <sys/socket.h>

// Routing table queries for the guest's routing interfaces (PF_ROUTE sockets
// and the source-address kernel control), answered from the Linux routing
// table through rtnetlink.
namespace DarlingServer::RouteLookup {
    struct Address {
        uint8_t family = 0; // Linux AF_INET or AF_INET6, 0 if absent
        uint8_t bytes[16] = {};
        size_t size() const { return family == AF_INET ? 4 : 16; }
        bool linkLocal() const { return family == AF_INET6 && bytes[0] == 0xfe && (bytes[1] & 0xc0) == 0x80; }
    };

    struct Route {
        Address destination; // network of the route (with `entry`) or the destination
        unsigned prefix = 0;
        Address gateway;
        Address source;      // preferred source address, if the kernel chose one
        unsigned type = 0;   // RTN_*
        unsigned protocol = 0; // RTPROT_*
        unsigned interface = 0;
        unsigned mtu = 0;
    };

    // Asks which route a packet to `destination` takes, limited to interface
    // `scope` if it is not 0. With `entry`, the answer describes the table
    // entry that matched (its prefix and gateway), otherwise the route
    // resolved for this destination (including the source address).
    // Returns 0 or a negative Linux errno.
    int lookup(const Address& destination, unsigned scope, bool entry, Route& route);

    enum class Change { Add, Delete, Replace };

    // Changes the table entry of the network `route.destination`/`route.prefix`. Of `route`, a deletion uses only that
    // and, for a scoped entry, the interface. A scoped entry (RTF_IFSCOPE) is one for sockets bound to its interface; the
    // others prefer any entry that is not. Returns 0 or a negative Linux errno: -EEXIST, -ESRCH.
    int change(Change operation, const Route& route, bool scoped);

    // macOS calls the loopback interface lo0, Linux calls it lo; the others keep their names.
    std::string interfaceNameFromHost(const std::string& name);
    unsigned interfaceIndex(const std::string& name);

    struct Interface {
        char name[IFNAMSIZ] = {}; // as the guest calls it
        unsigned short hardwareType = 0; // ARPHRD_*
        uint8_t hardware[6] = {};
        uint8_t hardwareLength = 0;
        unsigned mtu = 0;
    };

    bool describeInterface(unsigned index, Interface& interface);
}
