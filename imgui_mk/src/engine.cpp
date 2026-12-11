module;
#include <GLFW/glfw3.h>

module mkui;

import std;
import :backend;

namespace Mk::wg2::backend {

void PollEvents() { glfwPollEvents(); }
void WaitEventsTimeout(double seconds) { glfwWaitEventsTimeout(seconds); }
void SleepSeconds(double seconds) {
	if (seconds > 0.0) std::this_thread::sleep_for(std::chrono::duration<double>(seconds));
}
double Now() { return glfwGetTime(); }

} // namespace Mk::wg2::backend
