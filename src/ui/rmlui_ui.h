#pragma once

#include <cstdint>

struct SDL_GPUCommandBuffer;
struct SDL_GPUDevice;
struct SDL_GPUTexture;
struct SDL_Window;
union SDL_Event;

namespace lucent::clip {
struct Clip;
}
namespace lucent::bug_report {
class Draft;
}
namespace bug_report {
class Form;
}

namespace x2::ui {

/* Render after the guest pass and before command-buffer submission. */
void ui_render(struct SDL_GPUDevice *device,
               struct SDL_GPUCommandBuffer *command_buffer,
               struct SDL_GPUTexture *swapchain, uint32_t width,
               uint32_t height, struct SDL_Window *window);
void ui_gpu_shutdown(void);

/* The bug report's form (shared/bug-report) over the frozen frame: asked for
   with the draft it edits, built on the next ui_render, which also creates
   the overlay when nothing else has. The draft must outlive the form. */
/* `recording`, the last seconds before the report, plays in the form; it must
   outlive the form, and one without pictures shows nothing. */
void ui_bug_report_show(const lucent::bug_report::Draft &draft,
                        const lucent::clip::Clip &recording);
/* The form once built, else NULL. */
bug_report::Form *ui_bug_report_form(void);
void ui_bug_report_close(void);
/* Give the form a host event while it is shown; false when it is not. */
bool ui_bug_report_event(SDL_Event &event);

} // namespace x2::ui
