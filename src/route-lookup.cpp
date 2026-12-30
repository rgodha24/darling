/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 Lubos Dolezel */
#include <darlingserver/route-lookup.hpp>
#include <darlingserver/utility.hpp>

#include <cerrno>
#include <cstring>
#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <net/if_arp.h>
#include <sys/ioctl.h>
#include <sys/time.h>
#include <unistd.h>

using DarlingServer::FD;

namespace DarlingServer::RouteLookup {
    namespace {
        void copyAttribute(Address& address, int family, const struct rtattr* attribute) {
            size_t length = RTA_PAYLOAD(attribute);
            if (length != (family == AF_INET ? 4u : 16u))
                return;
            address.family = family;
            std::memcpy(address.bytes, RTA_DATA(attribute), length);
        }

        void appendAttribute(struct nlmsghdr& header, size_t capacity, unsigned short type, const void* data, size_t length) {
            auto attribute = reinterpret_cast<struct rtattr*>(reinterpret_cast<char*>(&header) + NLMSG_ALIGN(header.nlmsg_len));
            if (NLMSG_ALIGN(header.nlmsg_len) + RTA_SPACE(length) > capacity)
                return;
            attribute->rta_type = type;
            attribute->rta_len = RTA_LENGTH(length);
            std::memcpy(RTA_DATA(attribute), data, length);
            header.nlmsg_len = NLMSG_ALIGN(header.nlmsg_len) + RTA_ALIGN(attribute->rta_len);
        }

        void parseMetrics(const struct rtattr* item, Route& route) {
            int length = RTA_PAYLOAD(item);
            for (auto metric = static_cast<const struct rtattr*>(RTA_DATA(item)); RTA_OK(metric, length);
                    metric = RTA_NEXT(metric, length)) {
                if (metric->rta_type == RTAX_MTU && RTA_PAYLOAD(metric) == sizeof(uint32_t))
                    std::memcpy(&route.mtu, RTA_DATA(metric), sizeof(uint32_t));
            }
        }
    }

    namespace {
        void parseRoute(const struct nlmsghdr* header, Route& route, uint32_t* priority) {
            auto message = static_cast<const struct rtmsg*>(NLMSG_DATA(header));
            int family = message->rtm_family;
            route = Route{};
            route.prefix = message->rtm_dst_len;
            route.type = message->rtm_type;
            route.protocol = message->rtm_protocol;
            route.destination.family = family;
            int length = RTM_PAYLOAD(header);
            for (auto item = RTM_RTA(message); RTA_OK(item, length); item = RTA_NEXT(item, length)) {
                switch (item->rta_type) {
                    case RTA_DST: copyAttribute(route.destination, family, item); break;
                    case RTA_GATEWAY: copyAttribute(route.gateway, family, item); break;
                    case RTA_PREFSRC: copyAttribute(route.source, family, item); break;
                    case RTA_OIF:
                        if (RTA_PAYLOAD(item) == sizeof(uint32_t))
                            std::memcpy(&route.interface, RTA_DATA(item), sizeof(uint32_t));
                        break;
                    case RTA_PRIORITY:
                        if (priority && RTA_PAYLOAD(item) == sizeof(uint32_t))
                            std::memcpy(priority, RTA_DATA(item), sizeof(uint32_t));
                        break;
                    case RTA_METRICS: parseMetrics(item, route); break;
                }
            }
        }

        bool unspecified(const Address& address) {
            for (size_t index = 0; index < address.size(); ++index) {
                if (address.bytes[index])
                    return false;
            }
            return true;
        }

        // The metric that keeps a scoped entry behind the others.
        constexpr uint32_t scopedPriority = 1u << 30;

        // The entry of the main table for exactly the network of `wanted`, the one with the lowest metric; `usable`
        // chooses among them.
        template <typename Usable>
        int findEntry(const Address& destination, unsigned prefix, Route& route, uint32_t& best, Usable usable) {
            const int family = destination.family;
            FD netlink(socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC, NETLINK_ROUTE));
            if (netlink.fd() < 0)
                return -errno;
            struct timeval timeout = { 1, 0 };
            setsockopt(netlink.fd(), SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);
            struct {
                struct nlmsghdr header;
                struct rtmsg message;
            } request = {};
            request.header.nlmsg_len = NLMSG_LENGTH(sizeof request.message);
            request.header.nlmsg_type = RTM_GETROUTE;
            request.header.nlmsg_flags = NLM_F_REQUEST | NLM_F_DUMP;
            request.header.nlmsg_seq = 1;
            request.message.rtm_family = family;
            struct sockaddr_nl kernel = {};
            kernel.nl_family = AF_NETLINK;
            if (sendto(netlink.fd(), &request, request.header.nlmsg_len, 0,
                    reinterpret_cast<struct sockaddr*>(&kernel), sizeof kernel) < 0)
                return -errno;

            bool found = false;
            for (;;) {
                alignas(struct nlmsghdr) char buffer[16384];
                ssize_t size = recv(netlink.fd(), buffer, sizeof buffer, 0);
                if (size < 0)
                    return -errno;
                for (auto header = reinterpret_cast<struct nlmsghdr*>(buffer); NLMSG_OK(header, size);
                        header = NLMSG_NEXT(header, size)) {
                    if (header->nlmsg_type == NLMSG_DONE)
                        return found ? 0 : -ESRCH;
                    if (header->nlmsg_type == NLMSG_ERROR) {
                        auto error = static_cast<struct nlmsgerr*>(NLMSG_DATA(header));
                        return error->error ? error->error : -EIO;
                    }
                    if (header->nlmsg_type != RTM_NEWROUTE)
                        continue;
                    auto message = static_cast<struct rtmsg*>(NLMSG_DATA(header));
                    if (message->rtm_family != family || message->rtm_table != RT_TABLE_MAIN ||
                            message->rtm_dst_len != prefix)
                        continue;
                    Route candidate;
                    uint32_t priority = 0;
                    parseRoute(header, candidate, &priority);
                    if ((prefix && std::memcmp(candidate.destination.bytes, destination.bytes, destination.size()) != 0) ||
                            !usable(candidate, priority))
                        continue;
                    if (!found || priority < best) {
                        route = candidate;
                        best = priority;
                        found = true;
                    }
                }
            }
        }
    }

    namespace {
        // Linux takes 0.0.0.0 (and ::) as a destination for this host, while a
        // BSD routing table lookup of it finds the default route. The default
        // route of the main table with the lowest metric is that route.
        int lookupDefault(int family, unsigned scope, Route& route) {
            Address any;
            any.family = family;
            uint32_t priority;
            return findEntry(any, 0, route, priority, [scope](const Route& candidate, uint32_t) {
                return candidate.type == RTN_UNICAST && (!scope || candidate.interface == scope);
            });
        }

        int request(unsigned short type, unsigned short flags, const Route& route, uint32_t priority) {
            FD netlink(socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC, NETLINK_ROUTE));
            if (netlink.fd() < 0)
                return -errno;
            struct {
                struct nlmsghdr header;
                struct rtmsg message;
                char attributes[256];
            } request = {};
            request.header.nlmsg_len = NLMSG_LENGTH(sizeof request.message);
            request.header.nlmsg_type = type;
            request.header.nlmsg_flags = NLM_F_REQUEST | NLM_F_ACK | flags;
            request.header.nlmsg_seq = 1;
            request.message.rtm_family = route.destination.family;
            request.message.rtm_dst_len = route.prefix;
            request.message.rtm_table = RT_TABLE_MAIN;
            request.message.rtm_protocol = type == RTM_DELROUTE ? RTPROT_UNSPEC : RTPROT_STATIC;
            request.message.rtm_type = route.type;
            request.message.rtm_scope = type == RTM_DELROUTE ? RT_SCOPE_NOWHERE :
                route.gateway.family || route.type != RTN_UNICAST || route.destination.family == AF_INET6 ?
                    RT_SCOPE_UNIVERSE : RT_SCOPE_LINK;
            const uint32_t interface = route.interface, mtu = route.mtu;
            if (route.prefix)
                appendAttribute(request.header, sizeof request, RTA_DST, route.destination.bytes, route.destination.size());
            if (route.gateway.family)
                appendAttribute(request.header, sizeof request, RTA_GATEWAY, route.gateway.bytes, route.gateway.size());
            if (route.source.family && type != RTM_DELROUTE)
                appendAttribute(request.header, sizeof request, RTA_PREFSRC, route.source.bytes, route.source.size());
            if (interface)
                appendAttribute(request.header, sizeof request, RTA_OIF, &interface, sizeof interface);
            if (priority)
                appendAttribute(request.header, sizeof request, RTA_PRIORITY, &priority, sizeof priority);
            if (mtu && type != RTM_DELROUTE) {
                struct { struct rtattr header; uint32_t value; } metric = {};
                metric.header.rta_type = RTAX_MTU;
                metric.header.rta_len = RTA_LENGTH(sizeof metric.value);
                metric.value = mtu;
                appendAttribute(request.header, sizeof request, RTA_METRICS, &metric, sizeof metric);
            }

            struct sockaddr_nl kernel = {};
            kernel.nl_family = AF_NETLINK;
            if (sendto(netlink.fd(), &request, request.header.nlmsg_len, 0,
                    reinterpret_cast<struct sockaddr*>(&kernel), sizeof kernel) < 0)
                return -errno;
            struct {
                struct nlmsghdr header;
                struct nlmsgerr error;
                char rest[1024];
            } answer;
            ssize_t size = recv(netlink.fd(), &answer, sizeof answer, 0);
            if (size < 0)
                return -errno;
            return size >= ssize_t(NLMSG_LENGTH(sizeof(int))) && answer.header.nlmsg_type == NLMSG_ERROR ? answer.error.error : -EIO;
        }
    }

    int change(Change operation, const Route& route, bool scoped) {
        Route existing;
        uint32_t priority = 0;
        const unsigned interface = route.interface;
        int status = findEntry(route.destination, route.prefix, existing, priority,
            [scoped, interface](const Route& candidate, uint32_t metric) {
                return (metric == scopedPriority) == scoped && (!scoped || candidate.interface == interface);
            });
        if (status < 0 && status != -ESRCH)
            return status;
        if (operation == Change::Add) {
            if (status == 0)
                return -EEXIST;
            return request(RTM_NEWROUTE, NLM_F_CREATE | NLM_F_EXCL, route, scoped ? scopedPriority : 0);
        }
        if (status < 0)
            return status;
        if (operation == Change::Delete)
            return request(RTM_DELROUTE, 0, existing, priority);
        return request(RTM_NEWROUTE, NLM_F_CREATE | NLM_F_REPLACE, route, priority);
    }

    int lookup(const Address& destination, unsigned scope, bool entry, Route& route) {
        if (destination.family != AF_INET && destination.family != AF_INET6)
            return -EAFNOSUPPORT;
        if (unspecified(destination)) {
            int status = lookupDefault(destination.family, scope, route);
            // The address used toward the default router is the source of the route.
            Route resolved;
            if (!status && !entry && route.gateway.family == destination.family &&
                    lookup(route.gateway, route.interface, false, resolved) == 0)
                route.source = resolved.source;
            return status;
        }
        FD netlink(socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC, NETLINK_ROUTE));
        if (netlink.fd() < 0)
            return -errno;
        struct timeval timeout = { 1, 0 };
        setsockopt(netlink.fd(), SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);

        struct {
            struct nlmsghdr header;
            struct rtmsg message;
            char attributes[64];
        } request = {};
        request.header.nlmsg_len = NLMSG_LENGTH(sizeof request.message);
        request.header.nlmsg_type = RTM_GETROUTE;
        request.header.nlmsg_flags = NLM_F_REQUEST;
        request.header.nlmsg_seq = 1;
        request.message.rtm_family = destination.family;
        request.message.rtm_dst_len = destination.size() * 8;
        if (entry)
            request.message.rtm_flags = RTM_F_FIB_MATCH;
        appendAttribute(request.header, sizeof request, RTA_DST, destination.bytes, destination.size());
        if (scope) {
            uint32_t index = scope;
            appendAttribute(request.header, sizeof request, RTA_OIF, &index, sizeof index);
        }

        struct sockaddr_nl kernel = {};
        kernel.nl_family = AF_NETLINK;
        if (sendto(netlink.fd(), &request, request.header.nlmsg_len, 0,
                reinterpret_cast<struct sockaddr*>(&kernel), sizeof kernel) < 0)
            return -errno;

        alignas(struct nlmsghdr) char buffer[8192];
        ssize_t size = recv(netlink.fd(), buffer, sizeof buffer, 0);
        if (size < 0)
            return -errno;
        for (auto header = reinterpret_cast<struct nlmsghdr*>(buffer); NLMSG_OK(header, size);
                header = NLMSG_NEXT(header, size)) {
            if (header->nlmsg_type == NLMSG_ERROR) {
                auto error = static_cast<struct nlmsgerr*>(NLMSG_DATA(header));
                return error->error ? error->error : -EIO;
            }
            if (header->nlmsg_type != RTM_NEWROUTE)
                continue;
            auto message = static_cast<struct rtmsg*>(NLMSG_DATA(header));
            if (message->rtm_family != destination.family)
                return -EIO;
            parseRoute(header, route, nullptr);
            return 0;
        }
        return -EIO;
    }

    std::string interfaceNameFromHost(const std::string& name) {
        return name == "lo" ? "lo0" : name;
    }

    unsigned interfaceIndex(const std::string& name) {
        return name == "lo" ? 0 : if_nametoindex(name == "lo0" ? "lo" : name.c_str());
    }

    bool describeInterface(unsigned index, Interface& interface) {
        char hostName[IFNAMSIZ] = {};
        if (!if_indextoname(index, hostName))
            return false;
        std::strncpy(interface.name, interfaceNameFromHost(hostName).c_str(), IFNAMSIZ - 1);
        FD probe(socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0));
        if (probe.fd() < 0)
            return true;
        struct ifreq request = {};
        std::memcpy(request.ifr_name, hostName, IFNAMSIZ);
        if (ioctl(probe.fd(), SIOCGIFMTU, &request) == 0)
            interface.mtu = request.ifr_mtu;
        if (ioctl(probe.fd(), SIOCGIFHWADDR, &request) == 0) {
            interface.hardwareType = request.ifr_hwaddr.sa_family;
            if (interface.hardwareType == ARPHRD_ETHER) {
                std::memcpy(interface.hardware, request.ifr_hwaddr.sa_data, 6);
                interface.hardwareLength = 6;
            }
        }
        return true;
    }
}
