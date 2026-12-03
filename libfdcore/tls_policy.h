#ifndef FD_TLS_POLICY_H
#define FD_TLS_POLICY_H

#include <gnutls/gnutls.h>
#define FD_TLS_DEFAULT_PRIORITY "NORMAL:-VERS-ALL:+VERS-TLS1.3:+VERS-TLS1.2:+VERS-DTLS1.2"

static inline int fd_tls_priority_init(gnutls_priority_t *cache, const char *priority)
{
	const char *base = priority ? priority : FD_TLS_DEFAULT_PRIORITY;
	const char *error = NULL;
	const unsigned int *versions;
	int ret, count, i;

	ret = gnutls_priority_init(cache, base, &error);
	if (ret < 0) {
		LOG_E("Invalid TLS priorities '%s' at '%s': %s", base,
		      error ? error : "", gnutls_strerror(ret));
		return ret;
	}
	count = gnutls_priority_protocol_list(*cache, &versions);
	for (i = 0; i < count; i++) {
		switch (versions[i]) {
		case GNUTLS_SSL3:
		case GNUTLS_TLS1_0:
		case GNUTLS_TLS1_1:
		case GNUTLS_DTLS0_9:
		case GNUTLS_DTLS1_0:
			LOG_N("WARNING: TLS_Prio enables deprecated %s (older than TLS/DTLS 1.2); use only for legacy interoperability.",
			      gnutls_protocol_get_name(versions[i]));
			break;
		}
	}
	return ret;
}

#endif
