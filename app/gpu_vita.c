#include "gpu.h"

#include <psp2/gxm.h>
#include <stdlib.h>
#include <string.h>

#include "../third_party/vita2d/vita2d.h"
#include "ui.h"

struct Layer { vita2d_texture *t; };
static vita2d_texture *aside;

int gpu_init(void) {
	if (vita2d_init() < 0)
		return 0;
	vita2d_set_vblank_wait(1);
	aside = vita2d_create_empty_texture_rendertarget(SCREEN_W, SCREEN_H, SCE_GXM_TEXTURE_FORMAT_A8B8G8R8);
	return aside != NULL;
}

Layer *layer_new(int w, int h) {
	Layer *l = malloc(sizeof(*l));
	if (!l)
		return NULL;
	l->t = vita2d_create_empty_texture((unsigned)w, (unsigned)h);
	if (!l->t) {
		free(l);
		return NULL;
	}
	vita2d_texture_set_filters(l->t, SCE_GXM_TEXTURE_FILTER_LINEAR, SCE_GXM_TEXTURE_FILTER_LINEAR);
	return l;
}

void layer_free(Layer *l) {
	if (l)
		vita2d_free_texture(l->t);
	free(l);
}

void layer_put(Layer *l, int x, int y, int w, int h, const uint32_t *px, int stride) {
	char *to = vita2d_texture_get_datap(l->t);
	unsigned row = vita2d_texture_get_stride(l->t);
	for (int i = 0; i < h; i++)
		memcpy(to + (unsigned)(y + i) * row + x * 4, px + i * stride, (size_t)w * 4);
}

void layer_draw(const Layer *l, Place f, Place t, uint32_t tint) {
	if (tint == 0xFFFFFFFF)
		vita2d_draw_texture_part_scale(l->t, t.x, t.y, f.x, f.y, f.w, f.h, t.w / f.w, t.h / f.h);
	else
		vita2d_draw_texture_tint_part_scale(l->t, t.x, t.y, f.x, f.y, f.w, f.h, t.w / f.w, t.h / f.h, tint);
}

void gpu_fill(Place t, uint32_t c) { vita2d_draw_rectangle(t.x, t.y, t.w, t.h, c); }

void gpu_within(Box b) {
	if (!b.w) {
		vita2d_disable_clipping();
		return;
	}
	vita2d_enable_clipping();
	vita2d_set_clip_rectangle(b.x, b.y, b.x + b.w, b.y + b.h);
}

void gpu_start(void) {
	vita2d_start_drawing();
	vita2d_clear_screen();
}

void gpu_start_aside(void) {
	vita2d_pool_reset();
	vita2d_start_drawing_advanced(aside, 0);
	vita2d_clear_screen();
}

void gpu_end(void) {
	vita2d_end_drawing();
	vita2d_wait_rendering_done(); /* so that layers can be changed at once */
}

void gpu_show(void) { vita2d_swap_buffers(); }

void gpu_read_aside(uint32_t *px) { memcpy(px, vita2d_texture_get_datap(aside), SCREEN_W * SCREEN_H * 4); }

void gpu_read(uint32_t *px) { memcpy(px, vita2d_get_current_fb(), SCREEN_W * SCREEN_H * 4); }
