#include "tests.h"

static int add_result;
static int credential_calls;

static int mock_crt_import(gnutls_x509_crt_t **list, unsigned int *count,
			   const gnutls_datum_t *data, gnutls_x509_crt_fmt_t format,
			   unsigned int flags)
{
	(void)data;
	(void)format;
	(void)flags;
	*count = 2;
	*list = gnutls_malloc(*count * sizeof(**list));
	if (!*list)
		return GNUTLS_E_MEMORY_ERROR;
	memset(*list, 0, *count * sizeof(**list));
	return 0;
}

static int mock_crl_import(gnutls_x509_crl_t **list, unsigned int *count,
			   const gnutls_datum_t *data, gnutls_x509_crt_fmt_t format,
			   unsigned int flags)
{
	(void)data;
	(void)format;
	(void)flags;
	*count = 2;
	*list = gnutls_malloc(*count * sizeof(**list));
	if (!*list)
		return GNUTLS_E_MEMORY_ERROR;
	memset(*list, 0, *count * sizeof(**list));
	return 0;
}

static int mock_add_cas(gnutls_x509_trust_list_t list, const gnutls_x509_crt_t *cas,
			unsigned int count, unsigned int flags)
{
	(void)list;
	CHECK(1, cas != NULL);
	CHECK(2, count);
	CHECK(0, flags);
	return add_result;
}

static int mock_add_crls(gnutls_x509_trust_list_t list, const gnutls_x509_crl_t *crls,
			 unsigned int count, unsigned int flags, unsigned int verify_flags)
{
	(void)list;
	CHECK(1, crls != NULL);
	CHECK(2, count);
	CHECK(GNUTLS_TL_VERIFY_CRL, flags);
	CHECK(0, verify_flags);
	return add_result;
}

static int mock_set_file(gnutls_certificate_credentials_t credentials, const char *path,
			 gnutls_x509_crt_fmt_t format)
{
	(void)credentials;
	(void)path;
	(void)format;
	credential_calls++;
	return 2;
}

#define gnutls_x509_crt_list_import2 mock_crt_import
#define gnutls_x509_crl_list_import2 mock_crl_import
#define gnutls_x509_trust_list_add_cas mock_add_cas
#define gnutls_x509_trust_list_add_crls mock_add_crls
#define gnutls_certificate_set_x509_trust_file mock_set_file
#define gnutls_certificate_set_x509_crl_file mock_set_file
#include "fdd.tab.c"
#undef gnutls_certificate_set_x509_crl_file
#undef gnutls_certificate_set_x509_trust_file
#undef gnutls_x509_trust_list_add_crls
#undef gnutls_x509_trust_list_add_cas
#undef gnutls_x509_crl_list_import2
#undef gnutls_x509_crt_list_import2

static int parse_list(const char *directive, const char *path)
{
	extern void fddrestart(FILE *input);
	char config[] = BUILD_DIR "/tls-list-config-XXXXXX";
	FILE *input;
	int fd, ret;

	fd = mkstemp(config);
	CHECK(1, fd >= 0);
	input = fdopen(fd, "w+");
	CHECK(1, input != NULL);
	CHECK(0, unlink(config));
	CHECK(1, fprintf(input, "%s = \"%s\";\n", directive, path) > 0);
	CHECK(0, fflush(input));
	CHECK(0, fseek(input, 0, SEEK_SET));
	fddrestart(input);
	ret = fddparse(fd_g_config);
	CHECK(0, fclose(input));
	return ret;
}

int main(int argc, char *argv[])
{
	static const char *directives[] = { "TLS_CA", "TLS_CRL" };
	static const int results[] = { 0, 1, 2, GNUTLS_E_MEMORY_ERROR };
	char path[] = BUILD_DIR "/tls-list-data-XXXXXX";
	FILE *data;
	size_t i, j;
	int fd;

	INIT_FD();
	fd_g_config->cnf_file = "TLS list test";
	fd = mkstemp(path);
	CHECK(1, fd >= 0);
	data = fdopen(fd, "w");
	CHECK(1, data != NULL);
	CHECK(1, fputs("fixture", data) >= 0);
	CHECK(0, fclose(data));

	for (i = 0; i < sizeof(directives) / sizeof(directives[0]); i++) {
		for (j = 0; j < sizeof(results) / sizeof(results[0]); j++) {
			add_result = results[j];
			credential_calls = 0;
			CHECK(add_result == 2, parse_list(directives[i], path) == 0);
			CHECK(add_result == 2, credential_calls);
			free(fd_g_config->cnf_sec_data.ca_file);
			fd_g_config->cnf_sec_data.ca_file = NULL;
			free(fd_g_config->cnf_sec_data.crl_file);
			fd_g_config->cnf_sec_data.crl_file = NULL;
		}
	}
	CHECK(0, parse_list("ProcessingPeersPattern", "worker[0-9]*.example.com"));
	CHECK(0, regexec(&fd_g_config->cnf_processing_peers_pattern_regex,
			 "worker1.example.com", 0, NULL, 0));
	regfree(&fd_g_config->cnf_processing_peers_pattern_regex);
	CHECK(1, parse_list("ProcessingPeersPattern", "[") == 1);
	CHECK(0, unlink(path));
	PASSTEST();
}
