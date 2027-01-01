#pragma once

#include "defines.hpp"
#include "controller.hpp"
#include "settings.hpp"

namespace msrv {

class ContentTypeMap;

class Player;

class Router;

class SettingsStore;

class WorkQueue;

class BrowserController : public ControllerBase
{
public:
    BrowserController(
        Request* request, Player* player, const ContentTypeMap& contentTypes, SettingsDataPtr settings);
    ~BrowserController();

    ResponsePtr getRoots();
    ResponsePtr getEntries();
    ResponsePtr getArtwork();

    static void defineRoutes(
        Router* router, WorkQueue* workQueue, Player* player, const ContentTypeMap& contentTypes,
        SettingsDataPtr settings);

private:
    Player* player_;
    const ContentTypeMap& contentTypes_;
    SettingsDataPtr settings_;
};

}
