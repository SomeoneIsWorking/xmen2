/*
 * The pictures of a suspended game and what draws them, written and made
 * again. The bytes of textures and buffers are in the game's memory, which is
 * in place when these load; a target only the GPU holds is drawn anew by the
 * next frame.
 */
#pragma once

#include "../native/kept_state.h"
#include "d3d8_com.h"

void d3d8_iface_vtable_state(D3D8IfaceId id, x2::kept::Stream &stream);
void d3d8_resource_attach_destructor(D3D8Object *o);

namespace x2::d3d8 {

/* All of it. Loading, the window is open. */
void d3d8_kept_state(x2::kept::Stream &stream);

/* The parts, each its owner's. */
bool d3d8_device_exists(void);
void d3d8_objects_state(x2::kept::Stream &stream);
void d3d8_device_open_state(x2::kept::Stream &stream);
void d3d8_device_bound_state(x2::kept::Stream &stream);
void d3d8_shaders_state(x2::kept::Stream &stream);
void *d3d8_resource_state(void *resource, D3D8IfaceId kind,
                          x2::kept::Stream &stream);
void *d3d8_surface_state(void *surface, x2::kept::Stream &stream);
void *d3d8_device_attach(D3D8Object *device);
void *d3d8_direct3d8_attach(D3D8Object *direct3d8);
/* A reference to an object, by its guest address. */
void kept_object(D3D8Object *&object, x2::kept::Stream &stream);

} // namespace x2::d3d8
