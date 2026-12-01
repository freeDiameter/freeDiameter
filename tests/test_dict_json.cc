#include <freeDiameter/extension.h>
#include <json/json.h>
#include <json/SchemaValidator.h>
#include <sys/stat.h>

#include <cstdlib>
#include <string>

#define REQUIRE(condition) do { \
	if (!(condition)) { \
		fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
		exit(EXIT_FAILURE); \
	} \
} while (0)

static const char *replacement;
static const char *dictionary;
static bool truncate_dictionary;

static void replace_dictionary()
{
	if (replacement != NULL) {
		REQUIRE(rename(replacement, dictionary) == 0);
		replacement = NULL;
	}
}

int mock_stat(const char *path, struct stat *sb)
{
	int ret = stat(path, sb);
	replace_dictionary();
	return ret;
}

int mock_fstat(int fd, struct stat *sb)
{
	replace_dictionary();
	int ret = fstat(fd, sb);
	if (truncate_dictionary) {
		REQUIRE(truncate(dictionary, 0) == 0);
		truncate_dictionary = false;
	}
	return ret;
}

#define stat(path, sb) mock_stat(path, sb)
#define fstat(fd, sb) mock_fstat(fd, sb)
#include "../extensions/dict_json/dict_json.cc"
#undef fstat
#undef stat

static void write_json(const char *path, const char *contents)
{
	FILE *fp = fopen(path, "w");
	REQUIRE(fp != NULL);
	REQUIRE(fputs(contents, fp) >= 0);
	REQUIRE(fclose(fp) == 0);
}

int main()
{
	char directory[] = "dict-json-XXXXXX";
	REQUIRE(fd_libproto_init() == 0);
	REQUIRE(mkdtemp(directory) != NULL);
	std::string path = std::string(directory) + "/dictionary.json";
	std::string other = std::string(directory) + "/replacement.json";
	std::string fifo = std::string(directory) + "/fifo";
	Json::Value config;

	write_json(path.c_str(), "{\"Vendors\":[]}");
	write_json(other.c_str(), "{\"Types\":[],\"AVPs\":[]}");
	dictionary = path.c_str();
	replacement = other.c_str();
	REQUIRE(parse_json_from_file(dictionary, config));
	REQUIRE(replacement == NULL);
	REQUIRE(config.isMember("Vendors"));

	truncate_dictionary = true;
	REQUIRE(!parse_json_from_file(dictionary, config));
	REQUIRE(!truncate_dictionary);
	REQUIRE(!parse_json_from_file(NULL, config));
	REQUIRE(!parse_json_from_file(other.c_str(), config));
	REQUIRE(!parse_json_from_file(directory, config));
	REQUIRE(mkfifo(fifo.c_str(), 0600) == 0);
	REQUIRE(!parse_json_from_file(fifo.c_str(), config));
	write_json(dictionary, "{");
	REQUIRE(!parse_json_from_file(dictionary, config));

	REQUIRE(unlink(fifo.c_str()) == 0);
	REQUIRE(unlink(dictionary) == 0);
	REQUIRE(rmdir(directory) == 0);
	fd_libproto_fini();
	return EXIT_SUCCESS;
}
