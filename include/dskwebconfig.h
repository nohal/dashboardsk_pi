/******************************************************************************
 *
 * Project:  OpenCPN
 * Purpose:  DashboardSK Plugin
 * Author:   Pavel Kalian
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

#ifndef _DSKWEBCONFIG_H_
#define _DSKWEBCONFIG_H_

#include "dashboardsk.h"
#include "pi_common.h"
#include <string>

PLUGIN_BEGIN_NAMESPACE

/// Describe the current configuration as a form for the touch friendly
/// configuration page, see opencpn-libs/webconfig/README.md.
///
/// \param dsk Plugin logic to read the configuration from
/// \param dashboard_idx Dashboard to open, -1 for none
/// \param instrument_idx Instrument of the dashboard to open, -1 for none
/// \return JSON text in UTF-8
std::string BuildWebConfigForm(
    DashboardSK& dsk, int dashboard_idx = -1, int instrument_idx = -1);

/// Apply the values edited in the configuration page. The configuration is left
/// untouched if they are not valid.
///
/// \param dsk Plugin logic to configure
/// \param values Edited values of the form, JSON text in UTF-8
/// \param schema_path Path to the configuration JSON schema
/// \param error Set to the description of the problem on failure
/// \return true if the values were valid
bool ApplyWebConfig(DashboardSK& dsk, const std::string& values,
    const wxString& schema_path, wxString& error);

PLUGIN_END_NAMESPACE

#endif // _DSKWEBCONFIG_H_
