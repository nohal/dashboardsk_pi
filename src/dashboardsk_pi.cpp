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

#include "dashboardsk_pi.h"
#include "configvalidator.h"
#include "dashboardskguiimpl.h"
#ifdef __ANDROID__
#include "dskwebconfig.h"
#endif
#include <wx/ffile.h>
#include <wx/filename.h>
#include <wx/wfstream.h>

#include <cmath>
#include <optional>

extern "C" DECL_EXP opencpn_plugin* create_pi(void* ppimgr)
{
    return static_cast<opencpn_plugin*>(
        new DashboardSKPlugin::dashboardsk_pi(ppimgr));
}

extern "C" DECL_EXP void destroy_pi(opencpn_plugin* p) { delete p; }

PLUGIN_BEGIN_NAMESPACE
// the class factories, used to create and destroy instances of the PlugIn

//---------------------------------------------------------------------------------------------------------
//
//    DashboardSK PlugIn Implementation
//
//---------------------------------------------------------------------------------------------------------

//---------------------------------------------------------------------------------------------------------
//
//          PlugIn initialization and de-init
//
//---------------------------------------------------------------------------------------------------------

dashboardsk_pi::dashboardsk_pi(void* ppimgr)
    : opencpn_plugin_118(ppimgr)
    , m_leftclick_tool_id(-1)
    , m_color_scheme(PI_GLOBAL_COLOR_SCHEME_RGB)
    , m_shown(false)
    , m_dsk(nullptr)
    , m_oDC(nullptr)

{
    // Get a pointer to the opencpn display canvas, to use as a parent for the
    // dashboard
    m_parent_window = GetOCPNCanvasWindow();

    if (!wxDirExists(GetDataDir())) {
        wxFileName::Mkdir(GetDataDir(), wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
    }
    m_config_file = GetConfigDir() + "config.json";
    m_logo = GetBitmapFromSVGFile(
        GetDataDir() + "dashboardsk_pi_toggled.svg", 32, 32);
}

dashboardsk_pi::~dashboardsk_pi() { }

int dashboardsk_pi::Init()
{
    m_dsk = new DashboardSK(GetDataDir());
    m_dsk->SetUserDir(GetConfigDir());
    m_dsk->SetParentWindow(m_parent_window);
    m_dsk->SetParentPlugin(this);
    LoadConfig();

    wxString _svg_dashboardsk = GetDataDir() + "dashboardsk_pi.svg";
    wxString _svg_dashboardsk_rollover
        = GetDataDir() + "dashboardsk_pi_rollover.svg";
    wxString _svg_dashboardsk_toggled
        = GetDataDir() + "dashboardsk_pi_toggled.svg";
    AddLocaleCatalog(_T("opencpn-dashboardsk_pi"));

    if (m_shown) {
        m_leftclick_tool_id = InsertPlugInToolSVG(_T( "DashboardSK" ),
            std::move(_svg_dashboardsk_toggled),
            std::move(_svg_dashboardsk_rollover), std::move(_svg_dashboardsk),
            wxITEM_CHECK, _("DashboardSK"), _T( "" ), nullptr,
            DASHBOARDSK_TOOL_POSITION, 0, this);
    } else {
        m_leftclick_tool_id = InsertPlugInToolSVG(_T( "DashboardSK" ),
            std::move(_svg_dashboardsk), std::move(_svg_dashboardsk_rollover),
            std::move(_svg_dashboardsk_toggled), wxITEM_CHECK, _("DashboardSK"),
            _T( "" ), nullptr, DASHBOARDSK_TOOL_POSITION, 0, this);
    }

    return (WANTS_OVERLAY_CALLBACK | WANTS_OPENGL_OVERLAY_CALLBACK
        | WANTS_DYNAMIC_OPENGL_OVERLAY_CALLBACK | WANTS_TOOLBAR_CALLBACK
        | INSTALLS_TOOLBAR_TOOL | WANTS_PREFERENCES | WANTS_PLUGIN_MESSAGING
        | WANTS_MOUSE_EVENTS | WANTS_NMEA_EVENTS);
}

bool dashboardsk_pi::DeInit()
{
#ifdef __ANDROID__
    m_webconfig.Stop();
    m_webconfig.DeletePendingEvents();
#endif
    SaveConfig();
    delete m_oDC;
    m_oDC = nullptr;
    delete m_dsk;
    m_dsk = nullptr;
    return true;
}

int dashboardsk_pi::GetAPIVersionMajor() { return MY_API_VERSION_MAJOR; }

int dashboardsk_pi::GetAPIVersionMinor() { return MY_API_VERSION_MINOR; }

int dashboardsk_pi::GetPlugInVersionMajor() { return PLUGIN_VERSION_MAJOR; }

int dashboardsk_pi::GetPlugInVersionMinor() { return PLUGIN_VERSION_MINOR; }

int dashboardsk_pi::GetPlugInVersionPatch() { return PLUGIN_VERSION_PATCH; }

int dashboardsk_pi::GetPlugInVersionPost() { return PLUGIN_VERSION_TWEAK; }

const char* dashboardsk_pi::GetPlugInVersionPre() { return PKG_PRERELEASE; }

const char* dashboardsk_pi::GetPlugInVersionBuild() { return PKG_BUILD_INFO; }

wxBitmap* dashboardsk_pi::GetPlugInBitmap() { return &m_logo; }
wxString dashboardsk_pi::GetCommonName() { return _("DashboardSK"); }

wxString dashboardsk_pi::GetShortDescription()
{
    return _("SignalK dashboard PlugIn for OpenCPN");
}

wxString dashboardsk_pi::GetLongDescription()
{
    return _("Universal dashboard plugin for OpenCPN based on the SignalK data "
             "model.\n");
}

int dashboardsk_pi::GetToolbarToolCount() { return 1; }

void dashboardsk_pi::ShowPreferencesDialog(wxWindow* parent)
{
#ifdef __ANDROID__
    if (ShowWebConfig(-1, -1)) {
        return;
    }
#endif
    MainConfigFrameImpl mf(this, parent);
    mf.ShowModal();
}

void dashboardsk_pi::ShowPreferencesDialog(
    wxWindow* parent, int dashboard_idx, int instrument_idx)
{
#ifdef __ANDROID__
    if (ShowWebConfig(dashboard_idx, instrument_idx)) {
        return;
    }
#endif
    MainConfigFrameImpl mf(this, parent);
    mf.SelectInstrument(dashboard_idx, instrument_idx);
    mf.ShowModal();
}

#ifdef __ANDROID__
bool dashboardsk_pi::ShowWebConfig(int dashboard_idx, int instrument_idx)
{
    wxFFile f(GetDataDir() + "webconfig.js", "r");
    wxString js;
    if (!f.IsOpened() || !f.ReadAll(&js, wxConvUTF8)) {
        return false;
    }
    return m_webconfig.Open(
        BuildWebConfigForm(*m_dsk, dashboard_idx, instrument_idx),
        DSK_TO_STDSTRING_UTF8(js), [this](const std::string& values) {
            wxString error;
            if (!ApplyWebConfig(*m_dsk, values,
                    GetDataDir() + "dashboardsk.config.schema.json", error)) {
                wxMessageBox(error, _("Invalid configuration"),
                    wxOK | wxCENTRE | wxICON_ERROR);
                return;
            }
            SaveConfig();
        });
}
#endif

void dashboardsk_pi::OnToolbarToolCallback(int id)
{
    m_shown = !m_shown;
    if (id == 0)
        SetToolbarItemState(m_leftclick_tool_id, m_shown);
}

void dashboardsk_pi::SetColorScheme(PI_ColorScheme cs)
{
    m_color_scheme = cs;
#ifdef __ANDROID__
    m_webconfig.SetColorScheme(cs);
#endif
    if (m_dsk) {
        m_dsk->SetColorScheme(cs);
    }
}

void dashboardsk_pi::LoadConfig()
{
    LOG_VERBOSE("DashboardSK_pi: LoadConfig from %s", m_config_file.c_str());
    if (!wxFileExists(m_config_file)) {
        // Move config from the possibly read-only location on legacy installs
        // (see https://github.com/nohal/dashboardsk_pi/issues/66)
        wxString old_config = GetDataDir() + "config.json";
        if (wxFileExists(old_config)) {
            LOG_VERBOSE("DashboardSK_pi: moving %s to %s", old_config.c_str(),
                m_config_file.c_str());
            if (wxCopyFile(old_config, m_config_file, false))
                if (!wxRemoveFile(old_config)) {
                    LOG_VERBOSE("DashboardSK_pi: failed to remove %s ",
                        old_config.c_str());
                }
        }
        wxString sample_config = GetDataDir() + "sample_config.json";
        if (wxFileExists(sample_config)) {
            wxCopyFile(sample_config, m_config_file, false);
        }
    }
    if (wxFileExists(m_config_file)) {
        wxFFile f(m_config_file, "r");
        wxString text;
        if (!f.IsOpened() || !f.ReadAll(&text)) {
            LOG_VERBOSE("DashboardSK_pi: Can't load configuration from %s",
                m_config_file.c_str());
            return;
        }
        Json::Value config;
        if (!ParseJSON(text, config)) {
            LOG_VERBOSE("DashboardSK_pi: Can't parse configuration from %s",
                m_config_file.c_str());
            return;
        }
        wxString schema_errors;
        if (!ValidateConfigJSON(text,
                GetDataDir() + "dashboardsk.config.schema.json",
                "#/definitions/DashboardSK", schema_errors)) {
            // Log only - never block startup or discard the user's config
            LOG_VERBOSE(
                "DashboardSK_pi: Configuration does not match schema:\n%s",
                schema_errors.c_str());
        }
        m_shown = config.get("shown", false).asBool();
        m_dsk->ReadConfig(config["dashboardsk"]);
    }
}
void dashboardsk_pi::SaveConfig()
{
    Json::Value config;
    config["shown"] = m_shown;
    config["dashboardsk"] = m_dsk->GenerateJSONConfig();
    wxFFile f(m_config_file, "w");
    if (!f.IsOpened()) {
        LOG_VERBOSE("DashboardSK_pi: Can't save configuration to %s",
            m_config_file.c_str());
        return;
    }
    f.Write(DumpJSON(config), wxConvUTF8);
}

bool dashboardsk_pi::RenderOverlayMultiCanvas(
    wxDC& dc, PlugIn_ViewPort* vp, int canvasIndex, int priority)
{
    if (priority != OVERLAY_OVER_UI) {
        return false;
    }
    if (GetCanvasCount() > canvasIndex + 1) {
        // return false;
    }

    if (!vp || !m_shown) {
        return false;
    }

    if (m_oDC && m_oDC->IsGL()) {
        delete m_oDC;
        m_oDC = nullptr;
    }
    if (!m_oDC) {
        m_oDC = new dskDC(dc);
    }
    m_oDC->SetDC(&dc);
    m_oDC->SetVP(vp);
    // OpenCPN hands us a viewport in physical pixels (vp->pix_*,
    // GetCanvasPixLL) but a wxDC that draws in logical pixels. On a HiDPI
    // canvas that mismatch pushed everything down/right by the content scale
    // factor. Render at the canvas scale like the GL path (keeps bitmaps crisp
    // and ToPhys consistent), then compress physical->logical with the DC user
    // scale so coordinates land correctly. The GL path needs no user scale: its
    // viewport is physical.
    const double csf = GetOCPNCanvasWindow()->GetContentScaleFactor();
    m_oDC->SetContentScaleFactor(csf);
    double old_ux = 1.0, old_uy = 1.0;
    dc.GetUserScale(&old_ux, &old_uy);
    if (csf > 0.0) {
        dc.SetUserScale(old_ux / csf, old_uy / csf);
    }

    if (m_dsk) {
        m_dsk->Draw(m_oDC, vp, canvasIndex);
    }

    dc.SetUserScale(old_ux, old_uy);

    return true;
}

bool dashboardsk_pi::RenderGLOverlayMultiCanvas(
    wxGLContext* pcontext, PlugIn_ViewPort* vp, int canvasIndex, int priority)
{
    if (priority != OVERLAY_OVER_EMBOSS) {
        return false;
    }
    if (GetCanvasCount() > canvasIndex + 1) {
        // return false;
    }

    if (!vp) {
        return false;
    }

    if (!m_shown) {
        if (m_dsk) {
            m_dsk->ProcessData();
        }
        return false;
    }

    if (m_oDC && (!m_oDC->IsGL() || !m_oDC->CheckContext(pcontext))) {
        delete m_oDC;
        m_oDC = nullptr;
    }
    if (!m_oDC) {
        m_oDC = new dskDC(pcontext);

        // GLint dims[4] = { 0 };
        // glGetIntegerv(GL_VIEWPORT, dims);
        // GLint fbWidth = dims[2];
        // m_oDC->SetContentScaleFactor((double)fbWidth / vp->pix_width);
        m_oDC->SetContentScaleFactor(
            GetOCPNCanvasWindow()->GetContentScaleFactor());
    }
    // The size of the canvas changes, for example when a tablet is rotated
    m_oDC->SetVP(vp);
    glEnable(GL_BLEND);

    if (m_dsk) {
        m_dsk->Draw(m_oDC, vp, canvasIndex);
    }

    return true;
}

void dashboardsk_pi::SetPluginMessage(
    wxString& message_id, wxString& message_body)
{
    if (message_id.EndsWith(
            "_SIGNALK")) { // From the core application we receive
                           // "OCPN_CORE_SIGNALK", be prepared for other future
                           // sources following common naming convention
        if (m_dsk) {
            Json::Value v;
            if (ParseJSON(message_body, v)) {
                m_dsk->SendSKDelta(v);
            }
        }
    }
}

void dashboardsk_pi::SetPositionFixEx(PlugIn_Position_Fix_Ex& pfix)
{
    if (!m_dsk) {
        return;
    }
    m_dsk->SetOwnShipPosition(pfix.Lat, pfix.Lon);
    m_dsk->SetMagneticVariation(pfix.Var);
    // Cache the nav values OpenCPN fuses for own ship so instruments can fall
    // back to them when their Signal K key is unset or stale. Signal K units
    // are radians, so convert here once.
    constexpr double deg2rad_ = 0.017453292519943295;
    const auto valid = [](double v) { return !std::isnan(v); };
    m_dsk->SetOwnShipCOG(valid(pfix.Cog)
            ? std::optional<double>(pfix.Cog * deg2rad_)
            : std::nullopt);
    // Prefer the magnetic heading; derive it from true - variation otherwise.
    std::optional<double> heading_mag;
    if (valid(pfix.Hdm)) {
        heading_mag = pfix.Hdm * deg2rad_;
    } else if (valid(pfix.Hdt) && valid(pfix.Var)) {
        heading_mag = (pfix.Hdt - pfix.Var) * deg2rad_;
    }
    m_dsk->SetOwnShipHeadingMagnetic(heading_mag);
}

wxString dashboardsk_pi::GetDataDir() const
{
    return GetPluginDataDir("DashboardSK_pi") + wxFileName::GetPathSeparator()
        + "data" + wxFileName::GetPathSeparator();
}

wxString dashboardsk_pi::GetConfigDir() const
{
    wxString cfgPath = *GetpPrivateApplicationDataLocation()
        + wxFileName::GetPathSeparator() + "DashboardSK_pi"
        + wxFileName::GetPathSeparator();
    if (!wxDirExists(cfgPath))
        wxMkdir(cfgPath);
    return cfgPath;
}

wxBitmap dashboardsk_pi::GetBitmapFromSVG(
    const wxString& filename, const wxCoord w, const wxCoord h)
{
    return GetBitmapFromSVGFile(GetDataDir() + filename, w, h);
}

bool dashboardsk_pi::MouseEventHook(wxMouseEvent& event)
{
    return m_dsk->ProcessMouseEvent(event);
}

bool dashboardsk_pi::IsVisible() { return m_shown; }

int dashboardsk_pi::ToPhys(int x)
{
    if (m_oDC) {
        return x * m_oDC->GetContentScaleFactor();
    }
    return x;
}

double dashboardsk_pi::GetContentScaleFactor() const
{
    if (m_oDC) {
        return m_oDC->GetContentScaleFactor();
    }
    return 1.0;
}

PLUGIN_END_NAMESPACE
