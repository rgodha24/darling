#ifndef DARLING_EMULATION_MISC_SYSCTL_PCBLIST_H
#define DARLING_EMULATION_MISC_SYSCTL_PCBLIST_H

#define PCBLIST_HANDLER_DECL(name) \
	long name(const int* name, int nlen, void* old, unsigned long* oldlen, void* newp, unsigned long newlen)

PCBLIST_HANDLER_DECL(pcblist_tcp);
PCBLIST_HANDLER_DECL(pcblist_tcp64);
PCBLIST_HANDLER_DECL(pcblist_tcp_n);
PCBLIST_HANDLER_DECL(pcblist_udp);
PCBLIST_HANDLER_DECL(pcblist_udp64);
PCBLIST_HANDLER_DECL(pcblist_udp_n);
PCBLIST_HANDLER_DECL(pcblist_unix_stream);
PCBLIST_HANDLER_DECL(pcblist_unix_stream64);
PCBLIST_HANDLER_DECL(pcblist_unix_stream_n);
PCBLIST_HANDLER_DECL(pcblist_unix_dgram);
PCBLIST_HANDLER_DECL(pcblist_unix_dgram64);
PCBLIST_HANDLER_DECL(pcblist_unix_dgram_n);

#undef PCBLIST_HANDLER_DECL

#endif // DARLING_EMULATION_MISC_SYSCTL_PCBLIST_H
