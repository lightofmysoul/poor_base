#include <poor_tribuf.h>

struct frame {
	int number;
};

poor_tribuf_declare(frame_tribuf, struct frame);

struct screen {
	frame_tribuf frames;
};

struct other {
	int number;
};

struct other *draw(struct screen *screen);

struct other *draw(struct screen *screen) {
	return poor_tribuf_writable(&screen->frames);
}
