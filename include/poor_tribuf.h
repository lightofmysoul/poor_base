// SPDX-License-Identifier: MIT
/*
 * Copyright (C) 2026 Aleksandrov Stanislav <lightofmysoul@gmail.com>
 */
#ifndef POOR_TRIBUF_H
#define POOR_TRIBUF_H
#include <stdatomic.h>

/* A tribuf (triple buffer): a wait-free single-writer single-reader mailbox that keeps the latest value.
 *
 *  - Initialize with POOR_TRIBUF_INIT(...) or poor_tribuf_init(); a zeroed buffer is invalid.
 *
 *  - Writer thread: use poor_tribuf_writable() to get a slot. Write your stuff and then
 *    call poor_tribuf_publish().
 *
 *  - Reader thread: poor_tribuf_latest() returns the last published slot, you can keep it until
 *    you call poor_tribuf_latest() again.
 *
 *  - example:
 *
 * 	struct gpu_state {
 * 		int temperature;
 * 		unsigned frame_count;
 * 	};
 *
 * 	poor_tribuf_declare(gpu_state_tribuf, struct gpu_state);
 * 	static gpu_state_tribuf gpu = POOR_TRIBUF_INIT({ .temperature = 40, .frame_count = 0 });
 *
 * 	// Writer thread (GPU driver):
 * 	void gpu_driver_update(int temperature, unsigned frame_count) {
 * 		struct gpu_state *next = poor_tribuf_writable(&gpu);
 * 		next->temperature = temperature;
 * 		next->frame_count = frame_count;
 * 		poor_tribuf_publish(&gpu);
 * 	}
 *
 * 	// Reader thread:
 * 	void print_gpu_state(void) {
 * 		const struct gpu_state *state = poor_tribuf_latest(&gpu);
 * 		println("GPU: ", state->temperature, "C, frames: ", state->frame_count);
 * 	}
 */

#define poor_tribuf_declare(name, ...) h_tribuf_declare(name, h_tribuf_cat(h_tribuf_tag_, name), __VA_ARGS__)
#define POOR_TRIBUF_INIT(...) { .h_control = { .middle = 1, .writer = 2, .reader = 0 }, .h_slots = { __VA_ARGS__ } }
#define poor_tribuf_init(buf) h_tribuf_init_at(&(buf)->h_control)
#define poor_tribuf_slots(buf) (&(buf)->h_slots)
#define poor_tribuf_writable(buf) h_tribuf_writable(buf)
#define poor_tribuf_publish(buf) h_tribuf_publish_at(&(buf)->h_control)
#define poor_tribuf_latest(buf) h_tribuf_latest(buf)

/****** ------------------------------------------------------------------------------ *******/
/*** Internal implementation details. Not part of the public API; subject to change.       ***/
/****** ------------------------------------------------------------------------------ *******/

constexpr unsigned h_tribuf_slot_mask = 3;
constexpr unsigned h_tribuf_pending = 1u << 2;

struct h_tribuf {
	alignas(64) atomic_uint middle;
	alignas(64) unsigned writer;
	alignas(64) unsigned reader;
};

#define h_tribuf_cat(a, ...) h_tribuf_primitive_cat(a, __VA_ARGS__)
#define h_tribuf_primitive_cat(a, ...) a ## __VA_ARGS__

#define h_tribuf_declare(name, tag, ...)	\
	typedef struct tag {			\
		struct h_tribuf h_control;	\
		typeof(__VA_ARGS__) h_slots[3];	\
	} name

static inline void h_tribuf_init_at(struct h_tribuf *control) {
	atomic_init(&control->middle, 1);
	control->writer = 2;
	control->reader = 0;
}

static inline void h_tribuf_publish_at(struct h_tribuf *control) {
	const unsigned previous = atomic_exchange_explicit(&control->middle, control->writer | h_tribuf_pending,
							   memory_order_acq_rel);
	control->writer = previous & h_tribuf_slot_mask;
}

static inline unsigned h_tribuf_latest_at(struct h_tribuf *control) {
	if(atomic_load_explicit(&control->middle, memory_order_relaxed) & h_tribuf_pending) {
		const unsigned previous = atomic_exchange_explicit(&control->middle, control->reader, memory_order_acq_rel);
		control->reader = previous & h_tribuf_slot_mask;
	}
	return control->reader;
}

#define h_tribuf_writable(buf) (__extension__ ({				\
	auto const _tmp_tribuf_ = (buf);					\
	&_tmp_tribuf_->h_slots[_tmp_tribuf_->h_control.writer];			\
}))

#define h_tribuf_latest(buf) (__extension__ ({					\
	auto const _tmp_tribuf_ = (buf);					\
	&_tmp_tribuf_->h_slots[h_tribuf_latest_at(&_tmp_tribuf_->h_control)];	\
}))

#endif // POOR_TRIBUF_H
