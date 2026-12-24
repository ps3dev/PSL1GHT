/*! \file tcp.h
 \brief TCP socket options, for setsockopt() with IPPROTO_TCP.
*/

#ifndef __NETINET_TCP_H__
#define __NETINET_TCP_H__

/*! \brief Send small segments at once instead of gathering them (int, 0 or 1). */
#define TCP_NODELAY          1
/*! \brief Maximum segment size (int). */
#define TCP_MAXSEG           2

#endif
