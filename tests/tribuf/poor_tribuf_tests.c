#include <poor_tribuf.h>
#include <poor_array.h>
#include <poor_asan.h>
#include <assert.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

constexpr unsigned PENDING = 1u << 2;

struct frame {
	int number;
};

poor_tribuf_declare(frame_tribuf, struct frame);
poor_tribuf_declare(value_tribuf, uint64_t);
poor_tribuf_declare(text_tribuf, char[32]);

static volatile size_t picked = 1;

static bool is_zeroed(const void *addr, size_t bytes) {
	const unsigned char *byte = addr;
	for(size_t i = 0; i < bytes; i++)
		if(byte[i])
			return false;
	return true;
}

/* The middle word is the slot owned by neither thread, with PENDING while it is published and not taken yet */
#define is_owned(buf, middle_word, writer_slot, reader_slot) (atomic_load(&(buf)->h_control.middle) == (middle_word)	\
	&& (buf)->h_control.writer == (writer_slot) && (buf)->h_control.reader == (reader_slot))

/* Every slot is owned by exactly one of the middle, the writer and the reader */
static bool is_shared_out(const struct h_tribuf *control, bool pending) {
	const unsigned middle = atomic_load(&control->middle);

	if((middle & 3) > 2 || control->writer > 2 || control->reader > 2)
		return false;
	return (1u << (middle & 3) | 1u << control->writer | 1u << control->reader) == 7
	       && middle >> 2 == (pending ? 1u : 0u);
}

static int tribuf_init_test(void) {
	static value_tribuf zeros = POOR_TRIBUF_INIT();
	static value_tribuf values = POOR_TRIBUF_INIT(11, 22, 33);
	static struct {
		char tag;
		frame_tribuf frames;
	} screen = { .tag = 't', .frames = POOR_TRIBUF_INIT({ .number = 1 }, [2] = { .number = 3 }) };
	value_tribuf partial = POOR_TRIBUF_INIT(7);

	static_assert(_Generic(poor_tribuf_writable(&values), uint64_t *: 1, default: 0));
	static_assert(_Generic(poor_tribuf_latest(&values), uint64_t *: 1, default: 0));
	static_assert(_Generic(poor_tribuf_slots(&values), uint64_t (*)[3]: 1, default: 0));
	static_assert(_Generic((typeof(poor_tribuf_publish(&values)) *)nullptr, void *: 1, default: 0));
	static_assert(_Generic((typeof(poor_tribuf_init(&values)) *)nullptr, void *: 1, default: 0));

	assert(is_owned(&zeros, 1, 2, 0) && is_zeroed(&zeros.h_slots, sizeof(zeros.h_slots)));
	assert(*poor_tribuf_latest(&zeros) == 0 && *poor_tribuf_writable(&zeros) == 0 && is_owned(&zeros, 1, 2, 0));

	const uint64_t *initial = poor_tribuf_latest(&values);
	assert(initial == &values.h_slots[0] && *initial == 11 && poor_tribuf_latest(&values) == initial);
	assert(poor_tribuf_writable(&values) == &values.h_slots[2] && *poor_tribuf_writable(&values) == 33);
	assert(values.h_slots[1] == 22 && is_owned(&values, 1, 2, 0));
	poor_tribuf_publish(&values);
	assert(is_owned(&values, 2 | PENDING, 1, 0) && poor_tribuf_writable(&values) == &values.h_slots[1]);
	assert(*poor_tribuf_latest(&values) == 33 && is_owned(&values, 0, 1, 2));

	poor_tribuf_init(&values);
	assert(is_owned(&values, 1, 2, 0) && poor_tribuf_latest(&values) == initial);
	assert(poor_tribuf_writable(&values) == &values.h_slots[2]);
	assert(values.h_slots[0] == 11 && values.h_slots[1] == 22 && values.h_slots[2] == 33);

	assert(screen.tag == 't' && is_owned(&screen.frames, 1, 2, 0) && poor_tribuf_latest(&screen.frames)->number == 1);
	assert(screen.frames.h_slots[1].number == 0 && poor_tribuf_writable(&screen.frames)->number == 3);

	assert(is_owned(&partial, 1, 2, 0) && *poor_tribuf_latest(&partial) == 7);
	assert(partial.h_slots[1] == 0 && *poor_tribuf_writable(&partial) == 0);

	value_tribuf dirty;
	memset(&dirty, 0xa5, sizeof(dirty));
	poor_tribuf_init(&dirty);
	assert(is_owned(&dirty, 1, 2, 0) && poor_tribuf_latest(&dirty) == &dirty.h_slots[0]);
	assert(poor_tribuf_writable(&dirty) == &dirty.h_slots[2]);
	foreach_array_ref(poor_tribuf_slots(&dirty), slot)
		assert(*slot == UINT64_C(0xa5a5a5a5a5a5a5a5));
	return 0;
}

struct gpu_state {
	int temperature;
	unsigned frame_count;
};

poor_tribuf_declare(gpu_state_tribuf, struct gpu_state);

static gpu_state_tribuf example_gpu = POOR_TRIBUF_INIT({ .temperature = 40, .frame_count = 0 });

static void example_gpu_driver_update(int temperature, unsigned frame_count) {
	struct gpu_state *next = poor_tribuf_writable(&example_gpu);
	next->temperature = temperature;
	next->frame_count = frame_count;
	poor_tribuf_publish(&example_gpu);
}

static int tribuf_example_test(void) {
	const struct gpu_state *state = poor_tribuf_latest(&example_gpu);
	assert(state->temperature == 40 && state->frame_count == 0);

	example_gpu_driver_update(65, 1);
	example_gpu_driver_update(68, 2);

	state = poor_tribuf_latest(&example_gpu);
	assert(state->temperature == 68 && state->frame_count == 2);
	return 0;
}

/* Every history of STEPS completed operations is compared with a model of the latest value */
static int tribuf_histories_test(void) {
	constexpr unsigned STEPS = 16;

	for(unsigned history = 0; history < 1u << STEPS; history++) {
		value_tribuf values = POOR_TRIBUF_INIT();
		const uint64_t *held = poor_tribuf_latest(&values);
		uint64_t published = 0, taken = 0;

		for(unsigned step = 0; step < STEPS; step++) {
			if(history >> step & 1) {
				const uint64_t *latest = poor_tribuf_latest(&values);
				assert(*latest == published && (latest == held) == (published == taken));
				held = latest;
				taken = published;
			} else {
				uint64_t *writable = poor_tribuf_writable(&values);
				assert(writable != held && poor_tribuf_writable(&values) == writable);
				*writable = ++published;
				poor_tribuf_publish(&values);
			}
			assert(*held == taken && poor_tribuf_writable(&values) != held);
			assert(is_shared_out(&values.h_control, published != taken));
		}
		assert(*poor_tribuf_latest(&values) == published && is_shared_out(&values.h_control, false));
	}
	return 0;
}

static int tribuf_slots_test(void) {
	frame_tribuf frames = POOR_TRIBUF_INIT();
	const frame_tribuf *view = &frames;
	int number = 0;

	static_assert(_Generic(poor_tribuf_slots(&frames), struct frame (*)[3]: 1, default: 0));
	static_assert(_Generic(poor_tribuf_slots(view), const struct frame (*)[3]: 1, default: 0));
	static_assert(ARRAY_SIZE(poor_tribuf_slots(&frames)) == 3 && ARRAY_SIZE(poor_tribuf_slots(view)) == 3);

	foreach_array_ref(poor_tribuf_slots(&frames), slot)
		slot->number = ++number;
	assert(poor_tribuf_slots(&frames) == &frames.h_slots && poor_tribuf_slots(view) == &frames.h_slots);
	assert(poor_tribuf_latest(&frames) == &(*poor_tribuf_slots(&frames))[0] && poor_tribuf_latest(&frames)->number == 1);
	assert(poor_tribuf_writable(&frames) == &(*poor_tribuf_slots(&frames))[2]);
	poor_tribuf_publish(&frames);
	assert(poor_tribuf_writable(&frames) == &(*poor_tribuf_slots(&frames))[1]);
	assert(poor_tribuf_latest(&frames) == &(*poor_tribuf_slots(&frames))[2] && poor_tribuf_latest(&frames)->number == 3);

	number = 0;
	foreach_array_ref(poor_tribuf_slots(view), slot)
		number = number * 10 + slot->number;
	assert(number == 123);
	return 0;
}

static int answer(void) {
	return 42;
}

#define payload_test(type, first, second) {									\
	poor_tribuf_declare(typed_tribuf, type);								\
	typed_tribuf typed = POOR_TRIBUF_INIT(first);								\
	static_assert(_Generic(poor_tribuf_writable(&typed), typeof(type) *: 1, default: 0));			\
	static_assert(_Generic(poor_tribuf_latest(&typed), typeof(type) *: 1, default: 0));			\
	static_assert(_Generic(poor_tribuf_slots(&typed), typeof(type) (*)[3]: 1, default: 0));			\
	static_assert(sizeof(typed) == 192 + (3 * sizeof(type) + 63) / 64 * 64 && alignof(typed_tribuf) == 64);	\
	static_assert(offsetof(typed_tribuf, h_slots) == 192);							\
	assert(poor_tribuf_latest(&typed) == &typed.h_slots[0] && *poor_tribuf_latest(&typed) == (first));	\
	*poor_tribuf_writable(&typed) = (second);								\
	assert(poor_tribuf_writable(&typed) == &typed.h_slots[2] && *poor_tribuf_latest(&typed) == (first));	\
	poor_tribuf_publish(&typed);										\
	assert(poor_tribuf_latest(&typed) == &typed.h_slots[2] && *poor_tribuf_latest(&typed) == (second));	\
	*poor_tribuf_writable(&typed) = (first);								\
	poor_tribuf_publish(&typed);										\
	assert(poor_tribuf_latest(&typed) == &typed.h_slots[1] && *poor_tribuf_latest(&typed) == (first));	\
	assert(poor_tribuf_writable(&typed) == &typed.h_slots[0] && *poor_tribuf_writable(&typed) == (first));	\
}

static int tribuf_payload_test(void) {
	enum color : unsigned char { RED, GREEN, BLUE };
	static int target;

	payload_test(char, 'a', 'b')
	payload_test(bool, false, true)
	payload_test(short, -1, 2)
	payload_test(int, 1, -2)
	payload_test(uint64_t, 1, UINT64_MAX)
	payload_test(double, 0.5, -1.25)
	payload_test(long double, 0.5L, -1.25L)
	payload_test(enum color, GREEN, BLUE)
	payload_test(unsigned _BitInt(12), 1, 4095)
	payload_test(_BitInt(100), -1, 5)
	payload_test(int *, nullptr, &target)
	payload_test(const int *, &target, nullptr)
	payload_test(int (*)(void), nullptr, answer)

	poor_tribuf_declare(pair_tribuf, struct { int key, value; });
	pair_tribuf pairs = POOR_TRIBUF_INIT({ 1, 2 }, { .value = 4 });
	static_assert(sizeof(pairs) == 256 && sizeof(*poor_tribuf_writable(&pairs)) == 2 * sizeof(int));
	assert(poor_tribuf_latest(&pairs)->key == 1 && poor_tribuf_latest(&pairs)->value == 2);
	assert(pairs.h_slots[1].key == 0 && pairs.h_slots[1].value == 4);
	*poor_tribuf_writable(&pairs) = (typeof(pairs.h_slots[0])){ .key = 5, .value = 6 };
	poor_tribuf_publish(&pairs);
	poor_tribuf_writable(&pairs)->key = 7;
	assert(poor_tribuf_latest(&pairs)->key == 5 && poor_tribuf_latest(&pairs)->value == 6);
	assert(pairs.h_slots[1].key == 7 && pairs.h_slots[1].value == 4);
	return 0;
}

static int tribuf_array_payload_test(void) {
	poor_tribuf_declare(matrix_tribuf, int[2][3]);
	text_tribuf texts = POOR_TRIBUF_INIT("first", "second");
	matrix_tribuf matrices = POOR_TRIBUF_INIT({ { 1, 2, 3 }, { 4, 5, 6 } });

	static_assert(_Generic(poor_tribuf_writable(&texts), char (*)[32]: 1, default: 0));
	static_assert(_Generic(poor_tribuf_latest(&texts), char (*)[32]: 1, default: 0));
	static_assert(_Generic(poor_tribuf_slots(&texts), char (*)[3][32]: 1, default: 0));
	static_assert(_Generic(poor_tribuf_writable(&matrices), int (*)[2][3]: 1, default: 0));
	static_assert(_Generic(poor_tribuf_latest(&matrices), int (*)[2][3]: 1, default: 0));
	static_assert(sizeof(text_tribuf) == 192 + 128 && sizeof(matrix_tribuf) == 192 + 128);
	static_assert(ARRAY_SIZE(poor_tribuf_writable(&texts)) == 32 && ARRAY_SIZE(poor_tribuf_latest(&matrices)) == 2);

	const char (*seen)[32] = poor_tribuf_latest(&texts);
	char (*text)[32] = poor_tribuf_writable(&texts);
	assert(seen == &texts.h_slots[0] && !strcmp(*seen, "first") && !strcmp(texts.h_slots[1], "second"));
	assert(text == &texts.h_slots[2] && is_zeroed(text, sizeof(*text)));
	copy_array(text, "third");
	poor_tribuf_publish(&texts);
	text = poor_tribuf_writable(&texts);
	assert(text == &texts.h_slots[1] && !strcmp(*text, "second") && !strcmp(*seen, "first"));
	snprintf(*text, sizeof(*text), "%s", "fourth");
	seen = poor_tribuf_latest(&texts);
	assert(seen == &texts.h_slots[2] && !strcmp(*seen, "third"));
	poor_tribuf_publish(&texts);
	assert(!strcmp(*poor_tribuf_latest(&texts), "fourth") && !strcmp(*seen, "third"));

	int (*matrix)[2][3] = poor_tribuf_writable(&matrices);
	assert((*poor_tribuf_latest(&matrices))[1][2] == 6 && is_zeroed(matrix, sizeof(*matrix)));
	fill_array(&(*matrix)[1], 7);
	poor_tribuf_publish(&matrices);
	assert((*poor_tribuf_latest(&matrices))[0][0] == 0 && (*poor_tribuf_latest(&matrices))[1][2] == 7);
	assert(matrices.h_slots[0][0][0] == 1 && matrices.h_slots[0][1][2] == 6);
	return 0;
}

struct wide {
	alignas(128) int number;
};

struct page {
	alignas(4096) unsigned char bytes[4096];
};

poor_tribuf_declare(byte_tribuf, char);
poor_tribuf_declare(wide_tribuf, struct wide);
poor_tribuf_declare(page_tribuf, struct page);

struct pair {
	char tag;
	value_tribuf left;
	char between;
	text_tribuf right;
	char tail;
};

static int tribuf_layout_test(void) {
	static struct pair pairs[3];
	static wide_tribuf wides = POOR_TRIBUF_INIT({ .number = 1 });
	static page_tribuf pages = POOR_TRIBUF_INIT();
	struct pair *pair = &pairs[picked];

	static_assert(sizeof(struct h_tribuf) == 192 && alignof(struct h_tribuf) == 64);
	static_assert(offsetof(struct h_tribuf, middle) == 0 && offsetof(struct h_tribuf, writer) == 64);
	static_assert(offsetof(struct h_tribuf, reader) == 128);
	static_assert(sizeof(byte_tribuf) == 256 && alignof(byte_tribuf) == 64 && offsetof(byte_tribuf, h_slots) == 192);
	static_assert(sizeof(value_tribuf) == 256 && alignof(value_tribuf) == 64 && offsetof(value_tribuf, h_slots) == 192);
	static_assert(sizeof(wide_tribuf) == 256 + 3 * 128 && alignof(wide_tribuf) == 128);
	static_assert(offsetof(wide_tribuf, h_slots) == 256);
	static_assert(sizeof(page_tribuf) == 4 * 4096 && alignof(page_tribuf) == 4096);
	static_assert(offsetof(page_tribuf, h_slots) == 4096);
	static_assert(offsetof(struct pair, left) == 64 && offsetof(struct pair, between) == 320);
	static_assert(offsetof(struct pair, right) == 384 && offsetof(struct pair, tail) == 704);
	static_assert(sizeof(struct pair) == 768);

	poor_tribuf_init(&pair->left);
	poor_tribuf_init(&pair->right);
	*poor_tribuf_writable(&pair->left) = UINT64_MAX;
	(*poor_tribuf_writable(&pair->right))[0] = (*poor_tribuf_writable(&pair->right))[31] = 'x';
	poor_tribuf_publish(&pair->left);
	assert(is_owned(&pair->left, 2 | PENDING, 1, 0) && is_owned(&pair->right, 1, 2, 0));
	*poor_tribuf_writable(&pair->left) = UINT64_MAX;
	poor_tribuf_publish(&pair->right);
	assert(*poor_tribuf_latest(&pair->left) == UINT64_MAX && (*poor_tribuf_latest(&pair->right))[31] == 'x');
	assert(is_owned(&pair->left, 0, 1, 2) && is_owned(&pair->right, 0, 1, 2));
	(*poor_tribuf_writable(&pair->right))[0] = (*poor_tribuf_writable(&pair->right))[31] = 'y';
	assert(pair->left.h_slots[0] == 0 && pair->left.h_slots[1] == UINT64_MAX && pair->left.h_slots[2] == UINT64_MAX);
	assert(is_zeroed(&pair->right.h_slots[0], 32) && pair->right.h_slots[1][31] == 'y' && pair->right.h_slots[2][0] == 'x');
	assert(!pair->tag && !pair->between && !pair->tail);
	assert(is_zeroed(&pairs[0], sizeof(pairs[0])) && is_zeroed(&pairs[2], sizeof(pairs[2])));

	assert((uintptr_t)poor_tribuf_latest(&wides) % 128 == 0 && poor_tribuf_latest(&wides)->number == 1);
	assert(poor_tribuf_writable(&wides) == &wides.h_slots[2] && (uintptr_t)poor_tribuf_writable(&wides) % 128 == 0);
	poor_tribuf_writable(&wides)->number = 2;
	poor_tribuf_publish(&wides);
	assert(poor_tribuf_latest(&wides) == &wides.h_slots[2] && poor_tribuf_latest(&wides)->number == 2);

	assert(poor_tribuf_latest(&pages) == &pages.h_slots[0] && (uintptr_t)poor_tribuf_latest(&pages) % 4096 == 0);
	memset(poor_tribuf_writable(&pages), 0x5a, sizeof(struct page));
	poor_tribuf_publish(&pages);
	assert(poor_tribuf_latest(&pages) == &pages.h_slots[2] && (uintptr_t)poor_tribuf_latest(&pages) % 4096 == 0);
	assert(poor_tribuf_latest(&pages)->bytes[0] == 0x5a && poor_tribuf_latest(&pages)->bytes[4095] == 0x5a);
	assert(is_zeroed(&pages.h_slots[0], 2 * sizeof(struct page)) && is_owned(&pages, 0, 1, 2));
	return 0;
}

struct owner {
	char tag;
	value_tribuf values;
	char tail;
};

static int tribuf_place_test(void) {
	static struct owner owners[3];
	struct owner local[3] = {};
	struct owner *heap = aligned_alloc(alignof(struct owner), 3 * sizeof(*heap));
	value_tribuf *alone = aligned_alloc(alignof(value_tribuf), sizeof(*alone));
	assert(heap && alone);
	memset(heap, 0xa5, 3 * sizeof(*heap));
	memset(alone, 0xa5, sizeof(*alone));

	value_tribuf *tribufs[] = {&owners[picked].values, &local[picked].values, &heap[picked].values, alone};
	for(size_t i = 0; i < sizeof(tribufs) / sizeof(tribufs[0]); i++) {
		poor_tribuf_init(tribufs[i]);
		(*poor_tribuf_slots(tribufs[i]))[0] = i;
		assert(*poor_tribuf_latest(tribufs[i]) == i);
		for(uint64_t value = 1; value <= 4 + i; value++) {
			*poor_tribuf_writable(tribufs[i]) = value * 10 + i;
			poor_tribuf_publish(tribufs[i]);
		}
	}
	for(size_t i = 0; i < sizeof(tribufs) / sizeof(tribufs[0]); i++) {
		assert(is_shared_out(&tribufs[i]->h_control, true) && *poor_tribuf_latest(tribufs[i]) == (4 + i) * 10 + i);
		assert(is_shared_out(&tribufs[i]->h_control, false) && *poor_tribuf_latest(tribufs[i]) == (4 + i) * 10 + i);
	}

	assert(is_zeroed(&owners[0], sizeof(owners[0])) && is_zeroed(&owners[2], sizeof(owners[2])));
	assert(is_zeroed(&local[0], sizeof(local[0])) && is_zeroed(&local[2], sizeof(local[2])));
	assert(!owners[1].tag && !owners[1].tail && !local[1].tag && !local[1].tail);
	assert((unsigned char)heap[1].tag == 0xa5 && (unsigned char)heap[1].tail == 0xa5);
	free(heap);
	free(alone);
	return 0;
}

static int tribuf_expression_test(void) {
	value_tribuf values = POOR_TRIBUF_INIT(), others = POOR_TRIBUF_INIT();
	uint64_t sum = 0;

	for(uint64_t value = 1; value <= 4; poor_tribuf_publish(&values), value++)
		*poor_tribuf_writable(&values) = value;
	for(const uint64_t *seen = poor_tribuf_latest(&values); sum < 8; seen = poor_tribuf_latest(&values))
		sum += *seen;
	assert(sum == 8);

	const bool odd = picked;
	*(odd ? poor_tribuf_writable(&values) : poor_tribuf_writable(&others)) = 5;
	odd ? poor_tribuf_publish(&values) : poor_tribuf_publish(&others);
	auto seen = (poor_tribuf_publish(&others), poor_tribuf_latest(&values));
	static_assert(_Generic(seen, uint64_t *: 1, default: 0));
	assert(*seen == 5 && is_owned(&others, 2 | PENDING, 1, 0) && *poor_tribuf_latest(&others) == 0);

	if(*seen == 5)
		poor_tribuf_init(&values);
	else
		return 1;
	return poor_tribuf_latest(&values) == &values.h_slots[0] ? 0 : 1;
}

static int evals[3];
#define arg(i, x) (evals[i]++, (x))
#define once(...) do {											\
	memset(evals, 0, sizeof(evals));								\
	__VA_ARGS__;											\
	assert(evals[0] == 1 && evals[1] <= 1 && evals[2] <= 1);					\
} while(0)

static int tribuf_single_eval_test(void) {
	value_tribuf tribufs[2] = { POOR_TRIBUF_INIT(), POOR_TRIBUF_INIT() };
	int i = 0;

	*poor_tribuf_writable(&tribufs[i++]) = 5;
	assert(i == 1 && tribufs[0].h_slots[2] == 5 && tribufs[1].h_slots[2] == 0);
	poor_tribuf_publish(&tribufs[--i]);
	assert(i == 0 && is_owned(&tribufs[0], 2 | PENDING, 1, 0) && is_owned(&tribufs[1], 1, 2, 0));
	assert(*poor_tribuf_latest(&tribufs[i++]) == 5 && i == 1);
	assert(is_owned(&tribufs[0], 0, 1, 2) && is_owned(&tribufs[1], 1, 2, 0));
	assert(poor_tribuf_slots(&tribufs[--i]) == &tribufs[0].h_slots && i == 0);
	poor_tribuf_init(&tribufs[i++]);
	assert(i == 1 && is_owned(&tribufs[0], 1, 2, 0) && is_owned(&tribufs[1], 1, 2, 0));

	once(*poor_tribuf_writable(arg(0, &tribufs[1])) = 7);
	assert(tribufs[1].h_slots[2] == 7 && is_owned(&tribufs[1], 1, 2, 0));
	once(poor_tribuf_publish(arg(0, &tribufs[1])));
	assert(is_owned(&tribufs[1], 2 | PENDING, 1, 0) && is_owned(&tribufs[0], 1, 2, 0));
	once(assert(*poor_tribuf_latest(arg(0, &tribufs[1])) == 7));
	assert(is_owned(&tribufs[1], 0, 1, 2) && is_owned(&tribufs[0], 1, 2, 0));
	once(assert(poor_tribuf_slots(arg(0, &tribufs[1])) == &tribufs[1].h_slots));
	once(poor_tribuf_init(arg(0, &tribufs[1])));
	assert(is_owned(&tribufs[1], 1, 2, 0) && is_owned(&tribufs[0], 1, 2, 0));
	return 0;
}

static int tribuf_shadow_test(void) {
	poor_tribuf_declare(shadow_tribuf, char);
	shadow_tribuf outer = POOR_TRIBUF_INIT('a');

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wshadow"
	{
		poor_tribuf_declare(shadow_tribuf, struct frame);
		shadow_tribuf inner = POOR_TRIBUF_INIT({ .number = 1 });
		static_assert(_Generic(poor_tribuf_latest(&inner), struct frame *: 1, default: 0));
		static_assert(_Generic(poor_tribuf_latest(&outer), char *: 1, default: 0));
		poor_tribuf_writable(&inner)->number = 2;
		*poor_tribuf_writable(&outer) = 'b';
		poor_tribuf_publish(&inner);
		assert(poor_tribuf_latest(&inner)->number == 2 && *poor_tribuf_latest(&outer) == 'a');
	}
#pragma GCC diagnostic pop

	poor_tribuf_publish(&outer);
	assert(*poor_tribuf_latest(&outer) == 'b');
	return 0;
}

/* Only schedules the threads: it is relaxed to not give the payload a happens-before edge of its own */
static void wait_seen(const _Atomic uint64_t *seen, uint64_t value) {
	while(atomic_load_explicit(seen, memory_order_relaxed) < value)
		sched_yield();
}

constexpr unsigned RESOURCES = 8;
constexpr unsigned NO_RESOURCE = RESOURCES;
constexpr uint64_t POISON = UINT64_C(0x5150515051505150);
constexpr uint64_t HELD_PUBLISHES = 10000;
constexpr uint64_t LENT_PUBLISHES = 200000;

struct resource {
	uint64_t value;
	uint64_t inverse;
};

struct sample {
	uint64_t value;
	unsigned resource;
};

poor_tribuf_declare(sample_tribuf, struct sample);

/* Every published sample borrows a resource, which the writer takes back when it owns the sample again */
struct lender {
	sample_tribuf samples;
	_Atomic uint64_t seen;
	_Atomic unsigned phase;
	unsigned unused[RESOURCES];
	unsigned unused_head;
	unsigned unused_count;
	alignas(64) struct resource resources[RESOURCES];
};

#define LENDER_INIT { .samples = POOR_TRIBUF_INIT({ .resource = NO_RESOURCE }, { .resource = NO_RESOURCE },	\
						  { .resource = NO_RESOURCE }) }

static void lender_init(struct lender *lender) {
	for(unsigned i = 0; i < RESOURCES; i++) {
		lender->unused[i] = i;
		lender->resources[i] = (struct resource){ .value = POISON, .inverse = POISON };
	}
	lender->unused_count = RESOURCES;
	poor_asan_poison_object(&lender->resources);
}

/* Resources are reused in the order they were taken back, to keep them poisoned for as long as possible */
static void lender_take_back(struct lender *lender, struct sample *sample) {
	if(sample->resource == NO_RESOURCE)
		return;
	struct resource *resource = &lender->resources[sample->resource];

	*resource = (struct resource){ .value = POISON, .inverse = POISON };
	poor_asan_poison_object(resource);
	lender->unused[(lender->unused_head + lender->unused_count) % RESOURCES] = sample->resource;
	lender->unused_count++;
	sample->resource = NO_RESOURCE;
}

static void lender_publish(struct lender *lender, uint64_t value) {
	struct sample *sample = poor_tribuf_writable(&lender->samples);

	/* The reader may be using any resource but the one of the writable slot */
	lender_take_back(lender, sample);
	const unsigned index = lender->unused[lender->unused_head];
	struct resource *resource = &lender->resources[index];

	lender->unused_head = (lender->unused_head + 1) % RESOURCES;
	lender->unused_count--;
	poor_asan_unpoison_object(resource);
	*resource = (struct resource){ .value = value, .inverse = ~value };
	*sample = (struct sample){ .value = value, .resource = index };
	poor_tribuf_publish(&lender->samples);
}

static void lender_finish(struct lender *lender) {
	foreach_array_ref(poor_tribuf_slots(&lender->samples), sample)
		lender_take_back(lender, sample);
	assert(lender->unused_count == RESOURCES);
	poor_asan_unpoison_object(&lender->resources);
}

static bool sample_intact(const struct lender *lender, const struct sample *sample, uint64_t value) {
	if(sample->value != value || sample->resource >= RESOURCES)
		return false;
	const struct resource *resource = &lender->resources[sample->resource];
	return resource->value == value && resource->inverse == ~value;
}

static void phase_set(_Atomic unsigned *phase, unsigned value) {
	atomic_store(phase, value);
}

static void phase_wait(_Atomic unsigned *phase, unsigned value) {
	while(atomic_load(phase) < value)
		sched_yield();
}

static void *lender_hold(void *arg) {
	struct lender *lender = arg;
	const struct sample *first = poor_tribuf_latest(&lender->samples);

	assert(sample_intact(lender, first, 1));
	phase_set(&lender->phase, 1);
	/* The writer goes through the other two slots */
	phase_wait(&lender->phase, 2);
	assert(sample_intact(lender, first, 1));

	const struct sample *second = poor_tribuf_latest(&lender->samples);
	assert(second != first && sample_intact(lender, second, HELD_PUBLISHES));
	phase_set(&lender->phase, 3);
	/* The writer takes back the first slot and its resource */
	phase_wait(&lender->phase, 4);
	assert(sample_intact(lender, second, HELD_PUBLISHES));
	return nullptr;
}

static int tribuf_held_test(void) {
	static struct lender lender = LENDER_INIT;
	pthread_t thread;

	lender_init(&lender);
	struct sample *first = poor_tribuf_writable(&lender.samples);
	lender_publish(&lender, 1);
	assert(pthread_create(&thread, nullptr, lender_hold, &lender) == 0);
	phase_wait(&lender.phase, 1);

	for(uint64_t value = 2; value <= HELD_PUBLISHES; value++) {
		assert(poor_tribuf_writable(&lender.samples) != first);
		lender_publish(&lender, value);
	}
	assert(lender.unused_count == RESOURCES - 3);
	phase_set(&lender.phase, 2);
	phase_wait(&lender.phase, 3);

	/* The reader has put the first slot in the middle: the writer owns it only after the next publication */
	assert(poor_tribuf_writable(&lender.samples) != first);
	lender_publish(&lender, HELD_PUBLISHES + 1);
	assert(poor_tribuf_writable(&lender.samples) == first && first->value == 1 && first->resource != NO_RESOURCE);
	lender_take_back(&lender, first);
	assert(lender.unused_count == RESOURCES - 2);
	phase_set(&lender.phase, 4);

	assert(pthread_join(thread, nullptr) == 0);
	assert(sample_intact(&lender, poor_tribuf_latest(&lender.samples), HELD_PUBLISHES + 1));
	lender_finish(&lender);
	return 0;
}

static void *lender_read(void *arg) {
	struct lender *lender = arg;
	uint64_t last = 0;

	while(last < LENT_PUBLISHES) {
		const struct sample *sample = poor_tribuf_latest(&lender->samples);
		const uint64_t value = sample->value;

		assert(value >= last && value <= LENT_PUBLISHES);
		if(value == 0) {
			assert(sample->resource == NO_RESOURCE);
			sched_yield();
			continue;
		}
		assert(sample_intact(lender, sample, value));
		/* A borrowed resource outlives the publications made until the next poor_tribuf_latest() */
		sched_yield();
		assert(sample_intact(lender, sample, value));
		last = value;
		atomic_store_explicit(&lender->seen, last, memory_order_relaxed);
	}
	return nullptr;
}

static int tribuf_resource_test(void) {
	static struct lender lender = LENDER_INIT;
	pthread_t thread;

	lender_init(&lender);
	assert(pthread_create(&thread, nullptr, lender_read, &lender) == 0);
	for(uint64_t value = 1; value <= LENT_PUBLISHES; value++) {
		lender_publish(&lender, value);
		/* The reader has to take part before the last publication */
		if(value == 1 || value == LENT_PUBLISHES / 2)
			wait_seen(&lender.seen, value);
	}
	assert(pthread_join(thread, nullptr) == 0);
	lender_finish(&lender);
	return 0;
}

constexpr size_t PACKET_WORDS = 32;

struct packet {
	uint64_t sequence;
	uint64_t words[PACKET_WORDS];
};

poor_tribuf_declare(packet_tribuf, struct packet);

struct stream {
	packet_tribuf packets;
	_Atomic uint64_t seen;
	uint64_t limit;
	uint64_t reads;
};

static uint64_t packet_word(uint64_t sequence, size_t index) {
	return sequence ^ (UINT64_C(0x9e3779b97f4a7c15) * (index + 1));
}

static void packet_fill(struct packet *packet, uint64_t sequence) {
	packet->sequence = sequence;
	for(size_t i = 0; i < PACKET_WORDS; i++)
		packet->words[i] = packet_word(sequence, i);
}

static bool packet_intact(const struct packet *packet, uint64_t sequence) {
	for(size_t i = 0; i < PACKET_WORDS; i++)
		if(packet->words[i] != packet_word(sequence, i))
			return false;
	return packet->sequence == sequence;
}

static void *stream_read(void *arg) {
	struct stream *stream = arg;
	uint64_t last = 0;

	while(last < stream->limit) {
		const struct packet *packet = poor_tribuf_latest(&stream->packets);
		const uint64_t sequence = packet->sequence;

		assert(sequence >= last && sequence <= stream->limit && packet_intact(packet, sequence));
		sched_yield();
		assert(packet_intact(packet, sequence));
		if(sequence == last)
			continue;
		last = sequence;
		stream->reads++;
		atomic_store_explicit(&stream->seen, last, memory_order_relaxed);
	}
	return nullptr;
}

/* With 'every' the writer waits for the reader after each publication, so none of them is skipped */
static int stream_run(uint64_t limit, bool every) {
	static struct stream stream;
	pthread_t thread;

	stream.limit = limit;
	poor_tribuf_init(&stream.packets);
	foreach_array_ref(poor_tribuf_slots(&stream.packets), packet)
		packet_fill(packet, 0);
	assert(pthread_create(&thread, nullptr, stream_read, &stream) == 0);

	for(uint64_t sequence = 1; sequence <= limit; sequence++) {
		packet_fill(poor_tribuf_writable(&stream.packets), sequence);
		poor_tribuf_publish(&stream.packets);
		if(every || sequence == 1 || sequence == limit / 2)
			wait_seen(&stream.seen, sequence);
	}
	assert(pthread_join(thread, nullptr) == 0);
	assert(every ? stream.reads == limit : stream.reads >= 3 && stream.reads <= limit);
	assert(packet_intact(poor_tribuf_latest(&stream.packets), limit));
	return 0;
}

static int tribuf_threads_test(void) {
	return stream_run(200000, false);
}

static int tribuf_threads_every_test(void) {
	return stream_run(10000, true);
}

typedef int test_fn (void);

#define TEST_FN(fn) {#fn, fn}
static struct tests_struct {
	const char *test_name;
	test_fn *fn;
} tests[] = {
	TEST_FN(tribuf_init_test),
	TEST_FN(tribuf_example_test),
	TEST_FN(tribuf_histories_test),
	TEST_FN(tribuf_slots_test),
	TEST_FN(tribuf_payload_test),
	TEST_FN(tribuf_array_payload_test),
	TEST_FN(tribuf_layout_test),
	TEST_FN(tribuf_place_test),
	TEST_FN(tribuf_expression_test),
	TEST_FN(tribuf_single_eval_test),
	TEST_FN(tribuf_shadow_test),
	TEST_FN(tribuf_held_test),
	TEST_FN(tribuf_resource_test),
	TEST_FN(tribuf_threads_test),
	TEST_FN(tribuf_threads_every_test),
};

int main(int argc, char **argv) {
	if(argc != 2)
		return fprintf(stderr, "usage: %s test_name\n", argv[0]), 1;

	for(size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); i++)
		if(!strcmp(argv[1], tests[i].test_name))
			return tests[i].fn();

	return fprintf(stderr, "No test found with name: \"%s\"\n", argv[1]), 1;
}
