#ifndef X2_GPU_PIPELINE_STORE_H
#define X2_GPU_PIPELINE_STORE_H

#include "gpu_pipeline.h"

#include <vector>

#ifdef X2_WITH_SDL
namespace x2::gpu {

/*
 * The pipelines play has needed: the list the port ships
 * (gpu_pipeline_seed.inc) and what this player's own play added, kept in
 * derived/pipelines.txt beside the saves. They are built ahead on a thread
 * while the game starts and loads.
 */
void pipeline_store_start(
    SDL_GPUGraphicsPipeline *(*build)(const PipeKey *key));

/* The pipeline built ahead for `key`; null when the caller builds it. */
SDL_GPUGraphicsPipeline *pipeline_store_take(const PipeKey &key);

/* The caller had to build `key`; it is built ahead from the next start on. */
void pipeline_store_learn(const PipeKey &key);

/* Ends the thread; the pipelines nothing drew with, to be released. */
std::vector<SDL_GPUGraphicsPipeline *> pipeline_store_stop();

} // namespace x2::gpu
#endif
#endif
