#pragma once

#include "defines.hpp"
#include "controller.hpp"
#include "player_api.hpp"
#include "cache_support_filter.hpp"

namespace msrv {

class Player;

class Router;

class ContentTypeMap;

class WorkQueue;

class ArtworkController : public ControllerBase
{
public:
    ArtworkController(
        Request* request, Player* player, WorkQueue* utilityQueue, const ContentTypeMap& contentTypes);
    ~ArtworkController();

    ResponsePtr getCurrentArtwork();
    ResponsePtr getArtwork();

    static void defineRoutes(
        Router* router, WorkQueue* workQueue, WorkQueue* utilityQueue, Player* player,
        const ContentTypeMap& contentTypes);

private:
    static ResponsePtr getNotFoundResponse();

    ResponsePtr getResponse(ArtworkResult* result);

    Player* player_;
    WorkQueue* utilityQueue_;
    const ContentTypeMap& contentTypes_;

    MSRV_NO_COPY_AND_ASSIGN(ArtworkController);
};

}
