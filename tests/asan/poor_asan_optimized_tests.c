#include <poor_asan.h>
#include "poor_asan_tests.h"
#include <assert.h>

struct item {
	long long id;
	long long payload[3];
};

/* The item is poisoned before anything is stored in it, as a pool does with its slots.
 * GCC must not warn that it may be used uninitialized, which it does only when optimizing */
int main(void) {
	struct item item;

	poor_asan_poison_object(&item);
	assert(poor_asan_is_poisoned(&item) == asan_enabled);
	poor_asan_unpoison_object(&item);
	poor_asan_poison_region(&item.payload, sizeof(item.payload));
	assert(poor_asan_is_poisoned(&item.payload[2]) == asan_enabled && !poor_asan_is_poisoned(&item.id));
	poor_asan_unpoison_region(&item.payload, sizeof(item.payload));

	item.id = 1;
	return item.id != 1;
}
