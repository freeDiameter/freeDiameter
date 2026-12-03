#include "tests.h"
#include "tls_policy.h"
#include "cnxctx.h"

static int legacy_warnings;

static void capture_log(int level, const char *format, va_list args)
{
	char message[1024];
	vsnprintf(message, sizeof(message), format, args);
	if (level == FD_LOG_NOTICE &&
	    strstr(message, "WARNING: TLS_Prio enables deprecated "))
		legacy_warnings++;
	if (level >= FD_LOG_NOTICE)
		fprintf(stderr, "%s\n", message);
}

int main(int argc, char **argv)
{
	gnutls_priority_t cache;
	const unsigned int *versions;
	gnutls_session_t session;
	int count;

	INIT_FD();
	CHECK(0, fd_log_handler_register(capture_log));
	CHECK(0, fd_tls_priority_init(&cache, NULL));
	CHECK(0, legacy_warnings);
	count = gnutls_priority_protocol_list(cache, &versions);
	CHECK(3, count);
	CHECK(GNUTLS_TLS1_3, versions[0]);
	CHECK(GNUTLS_TLS1_2, versions[1]);
	CHECK(GNUTLS_DTLS1_2, versions[2]);
	gnutls_priority_deinit(cache);

	CHECK(0, fd_tls_priority_init(&cache,
		"NORMAL:-VERS-ALL:+VERS-TLS1.2"));
	CHECK(0, legacy_warnings);
	count = gnutls_priority_protocol_list(cache, &versions);
	CHECK(1, count);
	CHECK(GNUTLS_TLS1_2, versions[0]);
	gnutls_priority_deinit(cache);

	CHECK(0, fd_tls_priority_init(&cache,
		"NORMAL:-VERS-ALL:+VERS-TLS1.0:+VERS-TLS1.1:+VERS-DTLS1.0"));
	count = gnutls_priority_protocol_list(cache, &versions);
	CHECK(3, count);
	CHECK(GNUTLS_TLS1_0, versions[0]);
	CHECK(GNUTLS_TLS1_1, versions[1]);
	CHECK(GNUTLS_DTLS1_0, versions[2]);
	CHECK(3, legacy_warnings);
	gnutls_priority_deinit(cache);

	CHECK(0, fd_tls_prepare(&session, GNUTLS_CLIENT, 0,
		"NORMAL:-VERS-ALL:+VERS-TLS1.1", NULL));
	CHECK(4, legacy_warnings);
	gnutls_deinit(session);
	CHECK(EINVAL, fd_tls_prepare(&session, GNUTLS_CLIENT, 0,
		"INVALID-TLS-PRIORITY", NULL));
	CHECK(NULL, session);
	CHECK(0, fd_log_handler_unregister());
	PASSTEST();
}
