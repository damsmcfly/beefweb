#include "async_response.hpp"
#include "core_types.hpp"
#include "log.hpp"

namespace msrv {

ResponsePtr runSafely(const std::function<ResponsePtr()>& action)
{
    try
    {
        return action();
    }
    catch (InvalidRequestException& ex)
    {
        return Response::error(HttpStatus::S_400_BAD_REQUEST, ex.what());
    }
    catch (std::exception& ex)
    {
        logError("library request failed: %s", ex.what());
        return Response::error(HttpStatus::S_500_SERVER_ERROR, ex.what());
    }
}

ResponsePtr runInQueue(WorkQueue* queue, std::function<ResponsePtr()> action)
{
    auto promise = std::make_shared<boost::promise<ResponsePtr>>();
    auto result = promise->get_future();

    queue->enqueue([promise, action] { promise->set_value(runSafely(action)); });

    return Response::async(std::move(result));
}

}
