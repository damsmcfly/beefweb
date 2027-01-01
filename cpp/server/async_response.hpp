#pragma once

#include "response.hpp"
#include "work_queue.hpp"

#include <functional>

namespace msrv {

// Converts exceptions to error responses
ResponsePtr runSafely(const std::function<ResponsePtr()>& action);

// Creates response in specified queue. Action should not use controller, it does not exist anymore by that time.
ResponsePtr runInQueue(WorkQueue* queue, std::function<ResponsePtr()> action);

}
