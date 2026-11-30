#include <obs.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
	if (argc != 3)
		return 1;
	if (!obs_startup("en-US", NULL, NULL))
		return 2;
	obs_module_t *module = NULL;
	int result = obs_open_module(&module, argv[1], argv[2]);
	if (result != MODULE_SUCCESS || !module) {
		fprintf(stderr, "obs_open_module failed: %d\n", result);
		obs_shutdown();
		return 3;
	}
	if (!obs_init_module(module)) {
		obs_shutdown();
		return 4;
	}
	const char *name = NULL;
	const char *description = NULL;
	if (!obs_module_get_locale_string(module, "Plugin.Name", &name) || !name ||
	    !obs_module_get_locale_string(module, "Plugin.Description", &description) || !description ||
	    !obs_get_module_name(module) || strcmp(obs_get_module_name(module), name) ||
	    !obs_get_module_description(module) || strcmp(obs_get_module_description(module), description)) {
		fprintf(stderr, "Missing or incorrect localized plugin metadata\n");
		obs_shutdown();
		return 5;
	}
	obs_shutdown();
	return 0;
}
