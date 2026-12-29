/*
 * Draws a menu's models without the game, for tools/menu_view.py (plan 0281).
 *
 *   menu_scene SCENE.IGB WIDTH HEIGHT TIME OUT.rgb < items
 *
 * SCENE.IGB is the menu's own scene: a named transform for each item, some of
 * them animated; TIME is a part of the animation's length, as the layout says.
 * An input line is "ITEM<TAB>MODEL.IGB". Each model is drawn with its middle at
 * its item, farthest first, in the menus' flat 512x384 space. One line "ITEM x
 * y z width" for every transform goes to standard output, where the caller
 * places the text; width is its text box's.
 */
#include "igb.h"
#include "igb_internal.h"
#include "igb_mesh.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_PLACES = 512, MAX_PIECES = 4096, MAX_IMAGES = 512 };
static const float SPACE_WIDTH = 512.0F, SPACE_HEIGHT = 384.0F;

typedef struct {
  const char *name;
  float matrix[16]; /* row vectors: the translation is 12..14 */
} place;

typedef struct {
  float (*vertex)[9]; /* x y z, u v, r g b a */
  int count;          /* three to a triangle */
  uint8_t *texture;
  int width, height;
  float depth;
  int order;
} piece;

static igb scene;
static place places[MAX_PLACES];
static piece pieces[MAX_PIECES];
static int place_count, piece_count, out_width, out_height;
static uint8_t *picture;

static void refuse(const char *what, const char *which) {
  fprintf(stderr, "menu_scene: %s: %s\n", what, which);
  exit(1);
}

static const char *text_slot(int object, uint16_t slot) {
  int length = 0;
  const uint8_t *text = igb_obj_slot_blob(&scene, object, slot, &length);
  return text != NULL ? (const char *)text : "";
}

/* The entries of a list object, `size` bytes each. */
static const uint8_t *list_data(int list, int size, int *count) {
  *count = 0;
  if (list < 0) {
    return NULL;
  }
  const igb_object *memory =
      igb_object_by_index(&scene, igb_obj_slot_i32(&scene, list, 4));
  const int entries = igb_obj_slot_i32(&scene, list, 2);
  if (memory == NULL || memory->mem == NULL || entries <= 0 ||
      (size_t)entries * (size_t)size > memory->mem_size) {
    return NULL;
  }
  *count = entries;
  return memory->mem;
}

/* Two neighbouring keys of a sequence at `time`, and how far between. */
static int keys_at(int sequence, double time, int *from, float *part) {
  int count = 0;
  const uint8_t *data =
      list_data(igb_obj_slot_i32(&scene, sequence, 11), 8, &count);
  *from = 0;
  *part = 0.0F;
  if (data == NULL) {
    return 0;
  }
  int64_t before = 0, last = 0;
  memcpy(&last, data + (size_t)(count - 1) * 8, 8);
  const double now = time * (double)last;
  for (int i = 0; i < count; ++i) {
    int64_t at = 0;
    memcpy(&at, data + (size_t)i * 8, 8);
    if ((double)at > now) {
      if (i > 0) {
        *from = i - 1;
        *part = (float)((now - (double)before) / (double)(at - before));
      }
      return count;
    }
    before = at;
  }
  *from = count - 1;
  return count;
}

/* Moves an item along its keys; the menus only slide their items. */
static void animate(place *out, int sequence, double time) {
  int from = 0, points = 0;
  float part = 0.0F;
  if (keys_at(sequence, time, &from, &part) == 0) {
    return;
  }
  const float *point = (const float *)(const void *)list_data(
      igb_obj_slot_i32(&scene, sequence, 2), 12, &points);
  if (point != NULL && from < points) {
    const float *a = point + (size_t)from * 3;
    const float *b = from + 1 < points ? a + 3 : a;
    for (int k = 0; k < 3; ++k) {
      out->matrix[12 + k] = a[k] + (b[k] - a[k]) * part;
    }
  }
}

/* The width of the box an item's user data brings. */
static float box_width(int transform) {
  int count = 0;
  const uint8_t *children =
      list_data(igb_obj_slot_i32(&scene, transform, 7), 4, &count);
  if (children == NULL) {
    return 0.0F;
  }
  int32_t child = -1;
  memcpy(&child, children, sizeof child);
  const int box = igb_obj_slot_i32(&scene, child, 3);
  int low_bytes = 0, high_bytes = 0;
  const uint8_t *low = igb_obj_slot_blob(&scene, box, 2, &low_bytes);
  const uint8_t *high = igb_obj_slot_blob(&scene, box, 3, &high_bytes);
  if (!igb_obj_is(&scene, box, "igAABox") || low_bytes < 4 || high_bytes < 4) {
    return 0.0F;
  }
  float from = 0.0F, to = 0.0F;
  memcpy(&from, low, 4);
  memcpy(&to, high, 4);
  return to - from;
}

static void collect_places(double time) {
  for (int i = 0; i < scene.n_objects && place_count < MAX_PLACES; ++i) {
    int length = 0;
    if (!igb_obj_is(&scene, i, "igTransform")) {
      continue;
    }
    const uint8_t *matrix = igb_obj_slot_blob(&scene, i, 8, &length);
    if (matrix == NULL || length < 64) {
      continue;
    }
    place *out = &places[place_count++];
    out->name = text_slot(i, 2);
    memcpy(out->matrix, matrix, 64);
    const int sequence = igb_obj_slot_i32(&scene, i, 11);
    if (sequence >= 0) {
      animate(out, sequence, time);
    }
    printf("%s\t%.2f\t%.2f\t%.2f\t%.2f\n", out->name, (double)out->matrix[12],
           (double)out->matrix[13], (double)out->matrix[14],
           (double)box_width(i));
  }
}

static const place *find_place(const char *name) {
  for (int i = 0; i < place_count; ++i) {
    if (strcmp(places[i].name, name) == 0) {
      return &places[i];
    }
  }
  return NULL;
}

static void in_model(float out[3], const igb_mesh *mesh, uint32_t index) {
  const float *p = mesh->pos + (size_t)index * 3, *w = mesh->world;
  for (int k = 0; k < 3; ++k) {
    out[k] = p[0] * w[k] + p[1] * w[4 + k] + p[2] * w[8 + k] + w[12 + k];
  }
}

static void take_vertex(float out[9], const igb_mesh *mesh, uint32_t index,
                        const float to[16]) {
  float at[3];
  in_model(at, mesh, index);
  for (int k = 0; k < 3; ++k) {
    out[k] = at[0] * to[k] + at[1] * to[4 + k] + at[2] * to[8 + k] + to[12 + k];
  }
  out[3] = mesh->uv != NULL ? mesh->uv[index * 2] : 0.0F;
  out[4] = mesh->uv != NULL ? mesh->uv[index * 2 + 1] : 0.0F;
  for (int k = 0; k < 4; ++k) {
    /* Stored blue first. */
    const uint32_t channel = k < 3 ? 2U - (uint32_t)k : 3U;
    out[5 + k] =
        mesh->col != NULL ? (float)mesh->col[index * 4 + channel] : 255.0F;
  }
}

static void add_triangle(piece *out, const igb_mesh *mesh, const uint32_t *at,
                         const float to[16]) {
  if (at[0] == at[1] || at[1] == at[2] || at[0] == at[2]) {
    return;
  }
  for (int k = 0; k < 3; ++k) {
    if (at[k] >= (uint32_t)mesh->nverts) {
      return;
    }
  }
  for (int k = 0; k < 3; ++k) {
    take_vertex(out->vertex[out->count++], mesh, at[k], to);
  }
}

static void add_mesh(const igb *file, const igb_mesh *mesh,
                     const float to[16]) {
  if (piece_count == MAX_PIECES || mesh->nidx < 3) {
    return;
  }
  piece *out = &pieces[piece_count];
  out->order = piece_count++;
  out->vertex = calloc((size_t)mesh->nidx * 3, sizeof *out->vertex);
  int start = 0;
  const int runs =
      mesh->prim_type == 3 || mesh->num_prim < 1 ? 1 : mesh->num_prim;
  for (int run = 0; run < runs; ++run) {
    const int length = runs == 1 && mesh->num_prim <= 1
                           ? mesh->nidx
                           : (int)mesh->prim_len[run];
    const int step = mesh->prim_type == 3 ? 3 : 1;
    for (int i = 0; i + 2 < length && start + i + 2 < mesh->nidx; i += step) {
      const uint32_t *at = mesh->idx + start + i;
      const uint32_t fan[3] = {mesh->idx[start], at[1], at[2]};
      add_triangle(out, mesh, mesh->prim_type == 5 ? fan : at, to);
    }
    start += length;
  }
  for (int i = 0; i < out->count; ++i) {
    out->depth += out->vertex[i][1] / (float)out->count;
  }
  static igb_image images[MAX_IMAGES];
  const int found = igb_find_images(file, images, MAX_IMAGES);
  int number = 0;
  for (int i = 0; i < file->n_objects && number < found; ++i) {
    if (!igb_obj_is(file, i, "igImage")) {
      continue;
    }
    if (i == mesh->img_idx) {
      int length = 0;
      out->texture = igb_image_to_rgba(&images[number], &length);
      out->width = images[number].width;
      out->height = images[number].height;
      return;
    }
    ++number;
  }
}

/* `at` moved so that the model's middle, across and up, lies on it. */
static void centre(float out[16], const float at[16], const igb_scene *model) {
  float low[3] = {1e9F, 1e9F, 1e9F}, high[3] = {-1e9F, -1e9F, -1e9F};
  memcpy(out, at, 16 * sizeof *out);
  for (int i = 0; i < model->n_meshes; ++i) {
    for (int v = 0; v < model->meshes[i].nverts; ++v) {
      float point[3];
      in_model(point, &model->meshes[i], (uint32_t)v);
      for (int k = 0; k < 3; ++k) {
        low[k] = fminf(low[k], point[k]);
        high[k] = fmaxf(high[k], point[k]);
      }
    }
  }
  if (low[0] > high[0]) {
    return;
  }
  for (int k = 0; k < 3; k += 2) {
    out[12 + k] -= (low[0] + high[0]) / 2.0F * at[k] +
                   (low[2] + high[2]) / 2.0F * at[8 + k];
  }
}

static void add_model(const char *item, const char *path) {
  const place *at = find_place(item);
  if (at == NULL) {
    fprintf(stderr, "menu_scene: the scene has no place for %s\n", item);
    return;
  }
  igb file = {0};
  igb_scene found = {0};
  const igb_scene_options options = {.compose_transforms = 1};
  if (igb_open(&file, path) != 0) {
    refuse("not a model", path);
  }
  igb_scene_load(&file, &options, &found);
  float to[16];
  centre(to, at->matrix, &found);
  for (int i = 0; i < found.n_meshes; ++i) {
    add_mesh(&file, &found.meshes[i], to);
  }
  igb_scene_free(&found);
  igb_close(&file);
}

static int farther_first(const void *left, const void *right) {
  const piece *a = left, *b = right;
  if (a->depth != b->depth) {
    return a->depth > b->depth ? -1 : 1;
  }
  return a->order - b->order;
}

static void shade(const piece *from, const float value[6], uint8_t *pixel) {
  float colour[4] = {value[2], value[3], value[4], value[5]};
  if (from->texture != NULL) {
    int x = (int)floorf(value[0] * (float)from->width) % from->width;
    int y = (int)floorf(value[1] * (float)from->height) % from->height;
    x += x < 0 ? from->width : 0;
    y += y < 0 ? from->height : 0;
    const uint8_t *texel =
        from->texture + ((size_t)y * (size_t)from->width + (size_t)x) * 4;
    for (int k = 0; k < 4; ++k) {
      colour[k] *= (float)texel[k] / 255.0F;
    }
  }
  const float alpha = colour[3] / 255.0F;
  for (int k = 0; k < 3; ++k) {
    pixel[k] =
        (uint8_t)(colour[k] * alpha + (float)pixel[k] * (1.0F - alpha) + 0.5F);
  }
}

static void draw_triangle(const piece *from, float (*v)[9]) {
  const float scale = (float)out_height / SPACE_HEIGHT;
  const float left = ((float)out_width - SPACE_WIDTH * scale) / 2.0F;
  float x[3], y[3];
  for (int k = 0; k < 3; ++k) {
    x[k] = left + v[k][0] * scale;
    y[k] = (float)out_height - v[k][2] * scale;
  }
  const float area =
      (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
  if (fabsf(area) < 1e-6F) {
    return;
  }
  const int x0 = (int)fmaxf(0.0F, floorf(fminf(x[0], fminf(x[1], x[2]))));
  const int y0 = (int)fmaxf(0.0F, floorf(fminf(y[0], fminf(y[1], y[2]))));
  const int x1 = (int)fminf((float)out_width - 1.0F,
                            ceilf(fmaxf(x[0], fmaxf(x[1], x[2]))));
  const int y1 = (int)fminf((float)out_height - 1.0F,
                            ceilf(fmaxf(y[0], fmaxf(y[1], y[2]))));
  for (int row = y0; row <= y1; ++row) {
    for (int column = x0; column <= x1; ++column) {
      const float px = (float)column + 0.5F, py = (float)row + 0.5F;
      const float b =
          ((px - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (py - y[0])) / area;
      const float c =
          ((x[1] - x[0]) * (py - y[0]) - (px - x[0]) * (y[1] - y[0])) / area;
      if (b < 0.0F || c < 0.0F || b + c > 1.0F) {
        continue;
      }
      float value[6];
      for (int k = 0; k < 6; ++k) {
        value[k] =
            v[0][3 + k] * (1.0F - b - c) + v[1][3 + k] * b + v[2][3 + k] * c;
      }
      shade(from, value,
            picture + ((size_t)row * (size_t)out_width + (size_t)column) * 3);
    }
  }
}

int main(int argc, char **argv) {
  if (argc != 6) {
    refuse("usage", "menu_scene SCENE.IGB WIDTH HEIGHT TIME OUT.rgb < items");
  }
  out_width = atoi(argv[2]);
  out_height = atoi(argv[3]);
  if (out_width < 1 || out_width > 8192 || out_height < 1 ||
      out_height > 8192) {
    refuse("no such size", argv[2]);
  }
  if (igb_open(&scene, argv[1]) != 0) {
    refuse("not a scene", argv[1]);
  }
  collect_places(atof(argv[4]));
  char line[4096];
  while (fgets(line, sizeof line, stdin) != NULL) {
    line[strcspn(line, "\n")] = '\0';
    char *path = strchr(line, '\t');
    if (path == NULL) {
      refuse("no model on the line", line);
    }
    *path++ = '\0';
    add_model(line, path);
  }
  qsort(pieces, (size_t)piece_count, sizeof *pieces, farther_first);
  const size_t bytes = (size_t)out_width * (size_t)out_height * 3;
  picture = malloc(bytes);
  if (picture == NULL) {
    refuse("no memory for", argv[5]);
  }
  memset(picture, 40, bytes);
  for (int i = 0; i < piece_count; ++i) {
    for (int t = 0; t + 2 < pieces[i].count; t += 3) {
      draw_triangle(&pieces[i], pieces[i].vertex + t);
    }
  }
  FILE *out = fopen(argv[5], "wb");
  if (out == NULL || fwrite(picture, 1, bytes, out) != bytes ||
      fclose(out) != 0) {
    refuse("could not be written", argv[5]);
  }
  return 0;
}
