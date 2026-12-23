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

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>

#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#include <wx/app.h>

#include "dskwebconfig.h"
#include "webui.h"

using namespace DashboardSKPlugin;

namespace {

Json::Value Parse(const std::string& text)
{
    Json::Value v;
    REQUIRE(ParseJSON(wxString::FromUTF8(text.c_str()), v));
    return v;
}

std::string Dump(const Json::Value& v)
{
    return DSK_TO_STDSTRING_UTF8(DumpJSON(v));
}

/// Load the sample configuration shipped with the plugin
void LoadSample(DashboardSK& dsk)
{
    Json::Value config;
    REQUIRE(ParseJSONFile(DSK_SAMPLE_PATH, config));
    dsk.ReadConfig(config["dashboardsk"]);
}

int Connect(const std::string& url)
{
    sockaddr_in addr {};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(std::stoi(url.substr(url.rfind(':') + 1)));
    const int fd = socket(AF_INET, SOCK_STREAM, 0);
    REQUIRE(connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0);
    return fd;
}

/// Path part of an URL
std::string Path(const std::string& url)
{
    return url.substr(url.find('/', 7));
}

/// Send a raw request and return the whole response
std::string Request(const std::string& url, const std::string& request)
{
    const int fd = Connect(url);
    send(fd, request.data(), request.size(), MSG_NOSIGNAL);
    std::string out;
    char buf[4096];
    for (ssize_t n; (n = recv(fd, buf, sizeof(buf), 0)) > 0;) {
        out.append(buf, n);
    }
    close(fd);
    return out;
}

std::string Get(const std::string& url, const std::string& path)
{
    return Request(url, "GET " + path + " HTTP/1.1\r\nHost: x\r\n\r\n");
}

bool Has(const std::string& text, const std::string& what)
{
    return text.find(what) != std::string::npos;
}

}

TEST_CASE("Web config form describes all instruments", "[webconfig-form]")
{
    DashboardSK dsk(DSK_DATA_DIR);
    LoadSample(dsk);
    const Json::Value form = Parse(BuildWebConfigForm(dsk, 0, 1));
    CHECK(form["open"][0].asInt() == 0);
    CHECK(form["open"][1].asInt() == 1);

    Json::Value instruments;
    for (const auto& f : form["fields"][0]["fields"]) {
        if (f["key"] == "instruments") {
            instruments = f;
        }
    }
    const auto& variants = instruments["variants"];
    CHECK(variants.size() == DashboardSK::GetInstrumentTypes().GetCount());
    for (const auto& cls : variants.getMemberNames()) {
        CAPTURE(cls);
        CHECK(variants[cls]["defaults"]["class"].asString() == cls);
        for (const auto& f : variants[cls]["fields"]) {
            CAPTURE(f["key"].asString());
            CHECK(f["type"].asString() != "info");
            CHECK(variants[cls]["defaults"].isMember(f["key"].asString()));
        }
    }
    CHECK(form["data"]["skins"]["rudder.svg"].size() > 3);
    CHECK(form["data"]["skins"]["rudder.svg"]
        != form["data"]["skins"]["number_4.svg"]);
}

TEST_CASE("Web config applies edited values", "[webconfig-form]")
{
    DashboardSK dsk(DSK_DATA_DIR);
    LoadSample(dsk);
    const wxString before = DumpJSON(dsk.GenerateJSONConfig());
    Json::Value values = Parse(BuildWebConfigForm(dsk))["values"];
    wxString error;

    SECTION("Unchanged values do not recreate instruments")
    {
        const Instrument* instr = dsk.GetDashboard(0)->GetInstrument(0);
        CHECK(ApplyWebConfig(dsk, Dump(values), DSK_SCHEMA_PATH, error));
        CHECK(dsk.GetDashboard(0)->GetInstrument(0) == instr);
        CHECK(DumpJSON(dsk.GenerateJSONConfig()) == before);
    }
    SECTION("Only what was edited changes")
    {
        values["dashboards"][0]["instruments"][0]["name"] = "Žluťoučký";
        CHECK(ApplyWebConfig(dsk, Dump(values), DSK_SCHEMA_PATH, error));
        Json::Value expected = Parse(DSK_TO_STDSTRING_UTF8(before));
        expected["dashboards"][0]["instruments"][0]["config"]["name"]
            = "Žluťoučký";
        CHECK(DumpJSON(dsk.GenerateJSONConfig()) == DumpJSON(expected));
    }
    SECTION("New instruments are named after their key")
    {
        const Json::Value form = Parse(BuildWebConfigForm(dsk));
        Json::Value instr;
        for (const auto& f : form["fields"][0]["fields"]) {
            if (f["key"] == "instruments") {
                instr = f["variants"]["SimpleNumberInstrument"]["defaults"];
            }
        }
        instr["sk_key"] = "vessels.self.navigation.depth.SRC:any";
        values["dashboards"][0]["instruments"] = Json::Value(Json::arrayValue);
        values["dashboards"][0]["instruments"].append(instr);
        CHECK(ApplyWebConfig(dsk, Dump(values), DSK_SCHEMA_PATH, error));
        CHECK(dsk.GetDashboard(0)->GetInstrument(0)->GetName() == "depth");
    }
    SECTION("Everything can be deleted")
    {
        values["dashboards"] = Json::Value(Json::arrayValue);
        CHECK(ApplyWebConfig(dsk, Dump(values), DSK_SCHEMA_PATH, error));
        CHECK(dsk.GetDashboard(0) == nullptr);
        CHECK(Parse(BuildWebConfigForm(dsk))["values"]["dashboards"].isArray());
    }
    SECTION("Invalid values are rejected")
    {
        std::string body;
        SECTION("Not JSON") { body = "nonsense"; }
        SECTION("Other JSON") { body = "[1]"; }
        SECTION("Against the schema")
        {
            values["dashboards"][0]["page"] = "one";
            body = Dump(values);
        }
        SECTION("Unknown to the schema")
        {
            values["dashboards"][0]["instruments"][0]["title_font"]
                = Json::Value(Json::objectValue);
            body = Dump(values);
        }
        CHECK_FALSE(ApplyWebConfig(dsk, body, DSK_SCHEMA_PATH, error));
        CHECK_FALSE(error.IsEmpty());
        CHECK(DumpJSON(dsk.GenerateJSONConfig()) == before);
    }
}

TEST_CASE("Web config server", "[webconfig-server]")
{
    std::string saved;
    webui::Page server;
    const std::string url = server.Start("{\"form\":1}", "extra()",
        [&saved](const std::string& s) { saved = s; });
    REQUIRE_FALSE(url.empty());
    const std::string path = Path(url);

    SECTION("Serves the page and its data")
    {
        CHECK(Has(Get(url, path), "<!DOCTYPE html>"));
        CHECK(Has(Get(url, path + "form.json"), "\r\n\r\n{\"form\":1}"));
        CHECK(Has(Get(url, path + "extra.js"), "\r\n\r\nextra()"));
        CHECK(Has(Get(url, path + "saved.json"), "\r\n\r\nnull"));
        const std::string strings = Get(url, path + "strings.json");
        const Json::Value v = Parse(strings.substr(strings.find("\r\n\r\n")));
        CHECK(v["Save"].asString() == "Save");
    }
    SECTION("Follows the color scheme of OpenCPN")
    {
        const auto theme = [&server](PI_ColorScheme cs) {
            server.SetColorScheme(cs);
            const std::string u = server.Start("{}", "", {});
            const std::string page = Get(u, Path(u));
            const std::string key = "<html data-theme=\"";
            const size_t p = page.find(key) + key.size();
            return page.substr(p, page.find('"', p) - p);
        };
        CHECK(theme(PI_GLOBAL_COLOR_SCHEME_RGB) == "light");
        CHECK(theme(PI_GLOBAL_COLOR_SCHEME_DAY) == "light");
        CHECK(theme(PI_GLOBAL_COLOR_SCHEME_DUSK) == "dusk");
        CHECK(theme(PI_GLOBAL_COLOR_SCHEME_NIGHT) == "night");
    }
    SECTION("Needs the token")
    {
        CHECK(Has(Get(url, "/"), " 404 "));
        CHECK(Has(Get(url, "/form.json"), " 404 "));
        std::string wrong = path;
        wrong[1] = wrong[1] == '0' ? '1' : '0';
        CHECK(Has(Get(url, wrong + "form.json"), " 404 "));
        CHECK(Has(
            Request(url, "POST /save HTTP/1.1\r\nContent-Length: 2\r\n\r\n{}"),
            " 404 "));
        CHECK(Has(Request(url, "POST /close HTTP/1.1\r\n\r\n"), " 404 "));
    }
    SECTION("Can't close the page outside of Android")
    {
        CHECK(Has(
            Request(url, "POST " + path + "close HTTP/1.1\r\n\r\n"), " 501 "));
    }
    SECTION("Delivers saves as events")
    {
        const std::string body(300000, 'x');
        CHECK(Has(Request(url,
                      "POST " + path + "save HTTP/1.1\r\ncontent-length: "
                          + std::to_string(body.size()) + "\r\n\r\n" + body),
            " 200 "));
        CHECK(saved.empty());
        server.ProcessPendingEvents();
        CHECK(saved == body);
        // For a page reloaded later
        CHECK(Has(Get(url, path + "saved.json"), "\r\n\r\n" + body));
    }
    SECTION("Refuses oversized input")
    {
        CHECK(Has(Request(url,
                      "POST " + path
                          + "save HTTP/1.1\r\nContent-Length: "
                            "99999999\r\n\r\n"),
            " 413 "));
        CHECK(Has(Request(url, "GET /" + std::string(20000, 'x')), " 431 "));
    }
    SECTION("Stops promptly with an idle connection")
    {
        const int fd = Connect(url);
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        const auto start = std::chrono::steady_clock::now();
        server.Stop();
        CHECK(std::chrono::steady_clock::now() - start
            < std::chrono::milliseconds(700));
        close(fd);
    }
    SECTION("More instances work side by side")
    {
        webui::Page other;
        const std::string url2 = other.Start("{}", "", nullptr);
        CHECK(url2 != url);
        CHECK(Has(Get(url2, Path(url2)), " 200 "));
        CHECK(Has(Get(url, path), " 200 "));
        CHECK(Has(Get(url2, path), " 404 "));
    }
}

// Not a test, serves the configuration page of the sample configuration for
// work on it in a desktop browser. Run with "[webconfig]", the file with the
// Signal K data tree is optional: DSK_SK_TREE=tree.json
TEST_CASE("Serve web config", "[.][webconfig]")
{
    DashboardSK dsk(DSK_DATA_DIR);
    LoadSample(dsk);
    if (const char* tree = std::getenv("DSK_SK_TREE")) {
        REQUIRE(ParseJSONFile(tree, *dsk.GetSignalKTree()));
    }
    std::ifstream f(std::string(DSK_DATA_DIR) + "webconfig.js");
    std::stringstream js;
    js << f.rdbuf();
    webui::Page server;
    const std::string url = server.Start(
        BuildWebConfigForm(dsk), js.str(), [&dsk](const std::string& values) {
            wxString error;
            const bool ok = ApplyWebConfig(dsk, values, DSK_SCHEMA_PATH, error);
            printf("%s %s\n", ok ? "Applied" : "Rejected",
                DSK_TO_STDSTRING_UTF8(ok ? wxString(values) : error).c_str());
            fflush(stdout);
        });
    printf("%s\n", url.c_str());
    fflush(stdout);
    for (;;) {
        wxTheApp->ProcessPendingEvents();
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}
