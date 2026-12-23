/******************************************************************************
 *
 * Project:  OpenCPN
 * Purpose:  DashboardSK Plugin
 * Author:   Pavel Kalian
 *
 ******************************************************************************
 * This file is part of the DashboardSK plugin
 * (https://github.com/nohal/dashboardsk_pi).
 *   Copyright (C) 2022 by Pavel Kalian
 *   https://github.com/nohal
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, version 3, or (at your option) any later
 * version of the license.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 ******************************************************************************/

#include <catch2/catch_test_macros.hpp>

#include "pi_common.h"

#include "dashboard.h"
#include "dashboardsk.h"
#include "instrument.h"
#include "pager.h"
#include "simplenumberinstrument.h"

using namespace DashboardSKPlugin;

TEST_CASE("Dashboard Creation - properties set to defaults")
{
    Dashboard d(nullptr);

    Json::Value config = d.GenerateJSONConfig();
    REQUIRE(fromJsonVal(config["name"].asString()).IsSameAs(wxEmptyString));
    REQUIRE(config["canvas"].asInt() == 0);
    REQUIRE((Dashboard::anchor_edge)config["anchor"].asInt()
        == Dashboard::anchor_edge::bottom);
    REQUIRE(config["offset_h"].asInt() == DEFAULT_OFFSET_X);
    REQUIRE(config["offset_v"].asInt() == DEFAULT_OFFSET_Y);
    REQUIRE(config["spacing_h"].asInt() == DEFAULT_SPACING_H);
    REQUIRE(config["spacing_v"].asInt() == DEFAULT_SPACING_V);
    REQUIRE(config["enabled"].asBool() == true);
}

TEST_CASE("Dashboard Configuration Storage - if JSON not complete, defaults "
          "have to stay")
{
    Dashboard d(nullptr);
    Json::Value config;

    ParseJSON("{ \"name\": \"My Dashboard\" }", config);
    d.ReadConfig(config);
    config = d.GenerateJSONConfig();

    REQUIRE(fromJsonVal(config["name"].asString()).IsSameAs("My Dashboard"));
    REQUIRE(config["canvas"].asInt() == 0);
    REQUIRE((Dashboard::anchor_edge)config["anchor"].asInt()
        == Dashboard::anchor_edge::bottom);
    REQUIRE(config["offset_h"].asInt() == DEFAULT_OFFSET_X);
    REQUIRE(config["offset_v"].asInt() == DEFAULT_OFFSET_Y);
    REQUIRE(config["spacing_h"].asInt() == DEFAULT_SPACING_H);
    REQUIRE(config["spacing_v"].asInt() == DEFAULT_SPACING_V);
    REQUIRE(config["enabled"].asBool() == true);
}

TEST_CASE("Dashboard own-ship anchor survives configuration round trip")
{
    Dashboard d(nullptr);
    Json::Value config;
    ParseJSON("{ \"anchor\": 4 }", config);

    d.ReadConfig(config);

    REQUIRE(d.GetAnchorEdge() == Dashboard::anchor_edge::own_ship);
    REQUIRE(d.GenerateJSONConfig()["anchor"].asInt() == 4);
}

TEST_CASE("Pager - page changes when the button is released")
{
    DashboardSK dsk(DSK_DATA_DIR);
    Pager pager(&dsk);
    pager.AddPage(1);
    pager.AddPage(2);
    // Not drawn yet, so the pager is in the top left corner
    const auto send = [&pager](wxEventType type, int pos, bool left_down) {
        wxMouseEvent event(type);
        event.SetX(pos);
        event.SetY(pos);
        event.SetLeftDown(left_down);
        return pager.ProcessMouseEvent(event);
    };

    SECTION("Click")
    {
        CHECK(send(wxEVT_LEFT_DOWN, 1, true));
        CHECK(send(wxEVT_MOTION, 2, true));
        CHECK(pager.GetCurrentPage() == 1);
        CHECK(send(wxEVT_LEFT_UP, 2, false));
        CHECK(pager.GetCurrentPage() == 2);
        // Second one of two quick clicks
        CHECK(send(wxEVT_LEFT_DCLICK, 1, true));
        CHECK(send(wxEVT_LEFT_UP, 1, false));
        CHECK(pager.GetCurrentPage() == 1);
    }
    SECTION("Released or pressed elsewhere")
    {
        CHECK(send(wxEVT_LEFT_DOWN, 1, true));
        send(wxEVT_LEFT_UP, 5000, false);
        CHECK_FALSE(send(wxEVT_LEFT_DOWN, 5000, true));
        CHECK_FALSE(send(wxEVT_MOTION, 1, true));
        CHECK_FALSE(send(wxEVT_LEFT_UP, 1, false));
        CHECK(pager.GetCurrentPage() == 1);
    }
    SECTION("Long press")
    {
        CHECK(send(wxEVT_LEFT_DOWN, 1, true));
        send(wxEVT_RIGHT_DOWN, 5000, false);
        send(wxEVT_LEFT_UP, 1, false);
        CHECK(pager.GetCurrentPage() == 1);
    }
}
