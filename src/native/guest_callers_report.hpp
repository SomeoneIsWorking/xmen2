#pragma once

namespace x2::diagnostics {

/* Logs every return address on the current guest stack, innermost first. */
void guest_callers_report();

} // namespace x2::diagnostics
