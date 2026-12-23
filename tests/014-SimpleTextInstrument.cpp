/******************************************************************************
 *
 * Project:  OpenCPN
 * Purpose:  DashboardSK Plugin
 * Author:   Pavel Kalian
 *
 ******************************************************************************
 * This file is part of the DashboardSK plugin
 * (https://github.com/nohal/dashboardsk_pi).
 *   Copyright (C) 2026 by Pavel Kalian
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

#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

#include "dashboard.h"
#include "dashboardsk.h"
#include "simplepositioninstrument.h"
#include "simpletextinstrument.h"

using namespace DashboardSKPlugin;

TEMPLATE_TEST_CASE("Text and position instrument - value box spans the whole "
                   "width",
    "", SimpleTextInstrument, SimplePositionInstrument)
{
    DashboardSK dsk(DSK_DATA_DIR);
    TestType instrument(dsk.AddDashboard());
    // The placeholder shown without data is much shorter
    instrument.SetSetting(
        wxString("title"), wxString("A title longer than the value"));
    const wxImage image = instrument.Render(1.0).ConvertToImage();
    REQUIRE(image.HasAlpha());

    // A row through the lower half of the box with the value
    const int y = image.GetHeight() * 3 / 4;
    CHECK(image.GetAlpha(image.GetWidth() - 3, y) == 255);
    // The title does not reach the right edge
    CHECK(image.GetAlpha(image.GetWidth() - 3, 3) == 0);
}
