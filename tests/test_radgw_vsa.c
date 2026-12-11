#include "rgw_common.h"
#include <dlfcn.h>

#define REQUIRE(condition) do { \
	if (!(condition)) { \
		fprintf(stderr, "test_radgw_vsa:%d: %s\n", __LINE__, #condition); \
		exit(1); \
	} \
} while (0)

static unsigned char secret[] = "test-secret";

int rgw_clients_getkey(struct rgw_client *cli, unsigned char **key, size_t *key_len)
{
	(void)cli;
	*key = secret;
	*key_len = sizeof(secret) - 1;
	return 0;
}

char *rgw_clients_id(struct rgw_client *cli)
{
	(void)cli;
	return "test-client";
}

int rgw_clients_get_origin(struct rgw_client *cli, DiamId_t *fqdn, size_t *fqdnlen,
			   DiamId_t *realm, size_t *realmlen)
{
	(void)cli;
	(void)fqdn;
	(void)fqdnlen;
	(void)realm;
	(void)realmlen;
	fprintf(stderr, "Unexpected client origin lookup\n");
	return EINVAL;
}

static void *load(const char *path)
{
	void *handle = dlopen(path, RTLD_NOW | RTLD_LOCAL);
	if (!handle)
		fprintf(stderr, "dlopen %s: %s\n", path, dlerror());
	REQUIRE(handle);
	return handle;
}

static void load_dictionary(const char *path)
{
	void *handle = load(path);
	int (*init)(int, int, char *);
	*(void **)(&init) = dlsym(handle, "fd_ext_init");
	REQUIRE(init);
	REQUIRE(!init(FD_PROJECT_VERSION_MAJOR, FD_PROJECT_VERSION_MINOR, NULL));
}

static void add_attr(struct radius_msg *message, u8 type, const void *data, size_t length)
{
	REQUIRE(radius_msg_add_attr(message, type, data, length));
}

int main(int argc, char **argv)
{
	static const unsigned char vendor_prefix[] = {0, 0, 1, 55};
	static const unsigned char auth_state[] = "Diameter/host.example/example/test.example;1;2";
	static const unsigned char acct_class[] = "Diameter/test.example;1;2";
	static const unsigned char mac[16] = {0};
	struct dict_vendor_data vendor = {311, "Microsoft test"};
	struct dict_avp_data avp_data = {1, 311, "Test-Microsoft-String",
		AVP_FLAG_VENDOR, AVP_FLAG_VENDOR, AVP_TYPE_OCTETSTRING};
	struct dict_object *avp_model = NULL;
	struct avp *avp = NULL;
	struct avp_hdr *header;
	struct radius_msg *request, *answer = NULL;
	struct msg *diameter = NULL;
	struct rgwp_config *config = NULL;
	struct rgw_api *plugin;
	void *handle;
	unsigned char vendor_data[12];
	size_t vendor_len = sizeof(vendor_prefix);
	int accounting, expected = 0;

	REQUIRE(argc == 6);
	accounting = !strcmp(argv[4], "acct");
	REQUIRE(accounting || !strcmp(argv[4], "auth"));
	REQUIRE(!fd_core_initialize());
	fd_g_config->cnf_diamid = strdup("gateway.example");
	fd_g_config->cnf_diamrlm = strdup("example");
	REQUIRE(fd_g_config->cnf_diamid && fd_g_config->cnf_diamrlm);
	fd_g_config->cnf_diamid_len = strlen(fd_g_config->cnf_diamid);
	fd_g_config->cnf_diamrlm_len = strlen(fd_g_config->cnf_diamrlm);
	load_dictionary(argv[2]);
	load_dictionary(argv[3]);
	REQUIRE(!fd_dict_new(fd_g_config->cnf_dict, DICT_VENDOR, &vendor, NULL, NULL));
	REQUIRE(!fd_dict_new(fd_g_config->cnf_dict, DICT_AVP, &avp_data, NULL, &avp_model));

	handle = load(argv[1]);
	plugin = dlsym(handle, "rgwp_descriptor");
	REQUIRE(plugin && !strcmp(plugin->rgwp_name, argv[4]));
	REQUIRE(!plugin->rgwp_conf_parse(NULL, &config));
	request = radius_msg_new(accounting ? RADIUS_CODE_ACCOUNTING_REQUEST : RADIUS_CODE_ACCESS_REQUEST, 1);
	REQUIRE(request);
	add_attr(request, RADIUS_ATTR_NAS_IDENTIFIER, "nas", 3);
	if (accounting) {
		add_attr(request, RADIUS_ATTR_CLASS, acct_class, sizeof(acct_class) - 1);
		REQUIRE(radius_msg_add_attr_int32(request, RADIUS_ATTR_ACCT_STATUS_TYPE,
			RADIUS_ACCT_STATUS_TYPE_START));
	} else {
		add_attr(request, RADIUS_ATTR_STATE, auth_state, sizeof(auth_state) - 1);
		add_attr(request, RADIUS_ATTR_MESSAGE_AUTHENTICATOR, mac, sizeof(mac));
	}

	memcpy(vendor_data, vendor_prefix, vendor_len);
	if (!strcmp(argv[5], "zero") || !strcmp(argv[5], "zero_known")) {
		vendor_data[vendor_len++] = !strcmp(argv[5], "zero") ? 254 : 1;
		vendor_data[vendor_len++] = 0;
	} else if (!strcmp(argv[5], "one")) {
		vendor_data[vendor_len++] = 1;
		vendor_data[vendor_len++] = 1;
	} else if (!strcmp(argv[5], "oversized")) {
		vendor_data[vendor_len++] = 1;
		vendor_data[vendor_len++] = 3;
	} else if (!strcmp(argv[5], "valid")) {
		vendor_data[vendor_len++] = 254;
		vendor_data[vendor_len++] = 2;
		vendor_data[vendor_len++] = 1;
		vendor_data[vendor_len++] = 3;
		vendor_data[vendor_len++] = 'x';
		expected = 1;
	} else if (!strcmp(argv[5], "truncated")) {
		vendor_data[vendor_len++] = 1;
		vendor_data[vendor_len++] = 2;
		vendor_data[vendor_len++] = 1;
		vendor_data[vendor_len++] = 1;
		expected = 2;
	} else {
		REQUIRE(0);
	}
	add_attr(request, RADIUS_ATTR_VENDOR_SPECIFIC, vendor_data, vendor_len);
	if (accounting)
		radius_msg_finish_acct(request, secret, sizeof(secret) - 1);
	REQUIRE(!fd_msg_new(NULL, 0, &diameter));
	REQUIRE(!plugin->rgwp_rad_req(config, request, &answer, &diameter, NULL));
	REQUIRE(!answer);
	REQUIRE(!fd_msg_search_avp(diameter, avp_model, &avp));
	if (expected) {
		REQUIRE(avp);
		REQUIRE(!fd_msg_avp_hdr(avp, &header));
		REQUIRE(header->avp_value);
		REQUIRE(header->avp_value->os.len == (expected == 1 ? 1 : 0));
		if (expected == 1)
			REQUIRE(header->avp_value->os.data[0] == 'x');
	} else {
		REQUIRE(!avp);
	}
	REQUIRE(!fd_msg_free(diameter));
	radius_msg_free(request);
	free(request);
	plugin->rgwp_conf_free(config);
	REQUIRE(!dlclose(handle));
	REQUIRE(!fd_core_shutdown());
	REQUIRE(!fd_core_wait_shutdown_complete());
	return 0;
}
