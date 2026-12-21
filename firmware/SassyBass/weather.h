#pragma once
// ---------------------------------------------------------------------------
//  Weather for Billy: the get_weather tool fetches a forecast from Open-Meteo
//  (free, no API key, no signup) and hands Gemini a short plain-text summary
//  to say in character.
//
//  Location is set on the web page (city or ZIP), stored in personasDoc["weather"]
//  as {"place","lat","lon","units":"F"|"C"}. With nothing set, Billy guesses the
//  location from his internet connection (ip-api.com).
//
//  Plain HTTP on purpose: a second TLS session alongside the Gemini WebSocket
//  doesn't fit in internal RAM (that's what broke OTA in 1.0.17-1.0.19).
// ---------------------------------------------------------------------------
#include <HTTPClient.h>
#include <WiFi.h>
#include <ArduinoJson.h>
#include "persona.h"
#include "logtee.h"

struct WeatherPlace { String name; float lat = 0, lon = 0; bool ok = false; };

static bool httpGetJson(const String &url, JsonDocument &doc, JsonDocument *filter = nullptr) {
  WiFiClient client;
  HTTPClient http;
  http.setTimeout(6000);
  http.setConnectTimeout(4000);
  if (!http.begin(client, url)) return false;
  int code = http.GET();
  bool ok = false;
  if (code == 200) {
    String body = http.getString();
    DeserializationError e = filter ? deserializeJson(doc, body, DeserializationOption::Filter(*filter))
                                    : deserializeJson(doc, body);
    ok = !e;
    if (e) Log.printf("[weather] bad JSON from %s: %s\n", url.c_str(), e.c_str());
  } else {
    Log.printf("[weather] HTTP %d from %s\n", code, url.c_str());
  }
  http.end();
  return ok;
}

static String urlEncode(const String &s) {
  String o; char b[4];
  for (unsigned char c : s) {
    if (isalnum(c) || c == '-' || c == '_' || c == '.') o += (char)c;
    else if (c == ' ') o += "%20";
    else { snprintf(b, sizeof b, "%%%02X", c); o += b; }
  }
  return o;
}

static const char *usStateName(const String &abbr) {
  static const char *const st[][2] = {
    {"AL","Alabama"},{"AK","Alaska"},{"AZ","Arizona"},{"AR","Arkansas"},{"CA","California"},{"CO","Colorado"},
    {"CT","Connecticut"},{"DE","Delaware"},{"FL","Florida"},{"GA","Georgia"},{"HI","Hawaii"},{"ID","Idaho"},
    {"IL","Illinois"},{"IN","Indiana"},{"IA","Iowa"},{"KS","Kansas"},{"KY","Kentucky"},{"LA","Louisiana"},
    {"ME","Maine"},{"MD","Maryland"},{"MA","Massachusetts"},{"MI","Michigan"},{"MN","Minnesota"},{"MS","Mississippi"},
    {"MO","Missouri"},{"MT","Montana"},{"NE","Nebraska"},{"NV","Nevada"},{"NH","New Hampshire"},{"NJ","New Jersey"},
    {"NM","New Mexico"},{"NY","New York"},{"NC","North Carolina"},{"ND","North Dakota"},{"OH","Ohio"},{"OK","Oklahoma"},
    {"OR","Oregon"},{"PA","Pennsylvania"},{"RI","Rhode Island"},{"SC","South Carolina"},{"SD","South Dakota"},
    {"TN","Tennessee"},{"TX","Texas"},{"UT","Utah"},{"VT","Vermont"},{"VA","Virginia"},{"WA","Washington"},
    {"WV","West Virginia"},{"WI","Wisconsin"},{"WY","Wyoming"},{"DC","District of Columbia"}};
  for (auto &s : st) if (abbr.equalsIgnoreCase(s[0])) return s[1];
  return nullptr;
}

// "Austin", "Austin, TX", "Austin, Texas", "Paris, France" or a ZIP/postal code.
WeatherPlace geocode(String query) {
  WeatherPlace p;
  query.trim();
  if (query.isEmpty()) return p;
  String name = query, hint;
  int comma = query.indexOf(',');
  if (comma > 0) { name = query.substring(0, comma); hint = query.substring(comma + 1); name.trim(); hint.trim(); }
  if (const char *full = usStateName(hint)) hint = full;

  PDoc filter;
  JsonObject f = filter["results"].add<JsonObject>();
  for (const char *k : {"name", "latitude", "longitude", "admin1", "country", "country_code"}) f[k] = true;
  PDoc doc;
  bool isZip = name.length() >= 4 && strspn(name.c_str(), "0123456789- ") == name.length();
  String url = "http://geocoding-api.open-meteo.com/v1/search?count=10&language=en&format=json&name=" + urlEncode(name);
  if (isZip) url += "&countryCode=US";
  if (!httpGetJson(url, doc, &filter)) return p;

  JsonArray res = doc["results"].as<JsonArray>();
  JsonObject pick;
  for (JsonObject r : res) {
    if (hint.isEmpty()) { pick = r; break; }
    String a1 = r["admin1"] | "", co = r["country"] | "", cc = r["country_code"] | "";
    if (a1.equalsIgnoreCase(hint) || co.equalsIgnoreCase(hint) || cc.equalsIgnoreCase(hint)) { pick = r; break; }
  }
  if (pick.isNull() && res.size()) pick = res[0];
  if (pick.isNull()) return p;
  p.lat = pick["latitude"]; p.lon = pick["longitude"];
  String n = pick["name"] | "", a1 = pick["admin1"] | "", cc = pick["country_code"] | "";
  p.name = n;
  if (a1.length() && a1 != n) p.name += ", " + a1;
  if (cc.length() && cc != "US") p.name += ", " + String(pick["country"] | cc.c_str());
  p.ok = true;
  return p;
}

// Rough location from the public IP address (only used when no location is set).
WeatherPlace ipLocation() {
  WeatherPlace p;
  PDoc doc;
  if (!httpGetJson("http://ip-api.com/json/?fields=status,city,regionName,lat,lon", doc)) return p;
  if (String(doc["status"] | "") != "success") return p;
  p.lat = doc["lat"]; p.lon = doc["lon"];
  p.name = String(doc["city"] | "") + ", " + String(doc["regionName"] | "");
  p.ok = true;
  return p;
}

String weatherUnits() { return personasDoc["weather"]["units"] | "F"; }

WeatherPlace homePlace() {
  static WeatherPlace guessed;
  JsonObject w = personasDoc["weather"];
  if (!w.isNull() && w["lat"].is<float>()) {
    WeatherPlace p; p.name = w["place"] | ""; p.lat = w["lat"]; p.lon = w["lon"]; p.ok = true;
    return p;
  }
  if (!guessed.ok) {
    guessed = ipLocation();
    if (guessed.ok) Log.printf("[weather] no location set, guessed %s from the internet connection\n", guessed.name.c_str());
  }
  return guessed;
}

// Set from the web page. Returns the resolved place name, or "" if not found.
String setWeatherLocation(const String &query, const String &units) {
  JsonObject w = personasDoc["weather"].to<JsonObject>();
  w["units"] = units == "C" ? "C" : "F";
  if (query.length()) {
    WeatherPlace p = geocode(query);
    if (!p.ok) { savePersonas(); return ""; }
    w["query"] = query; w["place"] = p.name; w["lat"] = p.lat; w["lon"] = p.lon;
  }
  savePersonas();
  return w["place"] | "your area (guessed)";
}

static const char *wmoText(int c) {
  switch (c) {
    case 0: return "clear skies";
    case 1: return "mostly clear";
    case 2: return "partly cloudy";
    case 3: return "overcast";
    case 45: case 48: return "foggy";
    case 51: case 53: case 55: return "drizzle";
    case 56: case 57: return "freezing drizzle";
    case 61: return "light rain";
    case 63: return "rain";
    case 65: return "heavy rain";
    case 66: case 67: return "freezing rain";
    case 71: return "light snow";
    case 73: return "snow";
    case 75: return "heavy snow";
    case 77: return "snow grains";
    case 80: return "light showers";
    case 81: return "showers";
    case 82: return "heavy downpours";
    case 85: case 86: return "snow showers";
    case 95: return "thunderstorms";
    case 96: case 99: return "thunderstorms with hail";
    default: return "unknown conditions";
  }
}

static String clock12(const char *iso) {          // "2026-11-28T17:21" -> "5:21 PM"
  const char *t = iso ? strchr(iso, 'T') : nullptr;
  if (!t) return "";
  int h = atoi(t + 1), m = atoi(t + 4);
  char b[12]; snprintf(b, sizeof b, "%d:%02d %s", (h + 11) % 12 + 1, m, h < 12 ? "AM" : "PM");
  return b;
}

static String dayName(const char *iso) {          // "2026-11-28" -> "Saturday"
  struct tm t = {};
  if (!iso || sscanf(iso, "%d-%d-%d", &t.tm_year, &t.tm_mon, &t.tm_mday) != 3) return "";
  t.tm_year -= 1900; t.tm_mon -= 1; t.tm_hour = 12;
  mktime(&t);
  static const char *const d[] = {"Sunday","Monday","Tuesday","Wednesday","Thursday","Friday","Saturday"};
  return d[t.tm_wday % 7];
}

String personaType(JsonObject p);
JsonObject activePersona();

static const char *compass(int deg) {
  static const char *const d[] = {"north","north-northeast","northeast","east-northeast","east","east-southeast","southeast",
    "south-southeast","south","south-southwest","southwest","west-southwest","west","west-northwest","northwest","north-northwest"};
  return d[((deg % 360) * 16 + 180) / 360 % 16];
}

// when: now | today | tomorrow | week. place: optional other city.
String getWeather(const String &when, const String &placeQuery) {
  WeatherPlace p = placeQuery.length() ? geocode(placeQuery) : homePlace();
  if (!p.ok) return placeQuery.length() ? "couldn't find a place called " + placeQuery
                                        : "no weather location is set and it couldn't be guessed; ask the user to set it on the Captain's web page";

  bool F = weatherUnits() != "C";
  char ll[48]; snprintf(ll, sizeof ll, "latitude=%.4f&longitude=%.4f", p.lat, p.lon);
  String url = String("http://api.open-meteo.com/v1/forecast?") + ll +
    "&current=temperature_2m,apparent_temperature,relative_humidity_2m,weather_code,wind_speed_10m,wind_gusts_10m,precipitation,"
    "wind_direction_10m,pressure_msl,cloud_cover,dew_point_2m,visibility"
    "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max,sunrise,sunset,uv_index_max"
    "&timezone=auto&forecast_days=7" +
    (F ? "&temperature_unit=fahrenheit&wind_speed_unit=mph&precipitation_unit=inch" : "&wind_speed_unit=kmh");
  PDoc doc;
  if (!httpGetJson(url, doc)) return "the weather service didn't answer; tell the user to try again in a minute";

  const char *deg = F ? "F" : "C", *spd = F ? "mph" : "km/h";
  JsonObject c = doc["current"];
  JsonObject d = doc["daily"];
  auto day = [&](int i, bool withName) {
    String s;
    if (withName) s += dayName(d["time"][i] | "") + ": ";
    s += String(wmoText(d["weather_code"][i] | -1)) + ", high " + String(lround(d["temperature_2m_max"][i] | 0.0)) +
         ", low " + String(lround(d["temperature_2m_min"][i] | 0.0)) + ", " +
         String(d["precipitation_probability_max"][i] | 0) + "% chance of rain";
    return s;
  };

  String out = "Weather for " + p.name + " (degrees " + deg + "). ";
  if (when == "week") {
    out += "Next 7 days: ";
    for (int i = 0; i < 7 && !d["time"][i].isNull(); i++) out += day(i, true) + ". ";
  } else if (when == "tomorrow") {
    out += "Tomorrow (" + dayName(d["time"][1] | "") + "): " + day(1, false) + ".";
  } else if (personaType(activePersona()) == "pilot") {
    // Pilot briefing: wind in knots from a heading, altimeter, visibility, dewpoint (like an ATIS)
    float kmh = F ? (c["wind_speed_10m"] | 0.0) * 1.609f : (c["wind_speed_10m"] | 0.0);
    float gkmh = F ? (c["wind_gusts_10m"] | 0.0) * 1.609f : (c["wind_gusts_10m"] | 0.0);
    int dir = c["wind_direction_10m"] | 0;
    float vis = (c["visibility"] | 0.0) / 1609.f;     // metres -> statute miles
    char alt[16]; snprintf(alt, sizeof alt, "%.2f", (c["pressure_msl"] | 1013.0) * 0.02953f);
    out += "Current conditions, give them like an ATIS or a pilot weather briefing: wind " + String(dir) + " degrees (from the " +
           compass(dir) + ") at " + String(lround(kmh / 1.852f)) + " knots, gusting " + String(lround(gkmh / 1.852f)) +
           ", visibility " + String(vis >= 10 ? 10 : lround(vis)) + (vis >= 10 ? " plus" : "") + " statute miles, " +
           wmoText(c["weather_code"] | -1) + ", cloud cover " + String(c["cloud_cover"] | 0) + "%, temperature " +
           String(lround(c["temperature_2m"] | 0.0)) + ", dewpoint " + String(lround(c["dew_point_2m"] | 0.0)) +
           ", altimeter " + alt + " inches. Today: " + day(0, false) + ", sunset " + clock12(d["sunset"][0] | "") + ".";
  } else {
    out += "Right now: " + String(lround(c["temperature_2m"] | 0.0)) + " degrees, feels like " +
           String(lround(c["apparent_temperature"] | 0.0)) + ", " + wmoText(c["weather_code"] | -1) +
           ", humidity " + String(c["relative_humidity_2m"] | 0) + "%, wind " + String(lround(c["wind_speed_10m"] | 0.0)) +
           " " + spd + " gusting " + String(lround(c["wind_gusts_10m"] | 0.0)) + ". Today: " + day(0, false) +
           ", UV index " + String(lround(d["uv_index_max"][0] | 0.0)) + ", sunrise " + clock12(d["sunrise"][0] | "") +
           ", sunset " + clock12(d["sunset"][0] | "") + ".";
  }
  return out;
}

static const char WEATHER_TOOL_DECL[] PROGMEM = R"JSON(
  {"name":"get_weather",
   "description":"Get the real current weather and forecast. Always call this when asked about weather, temperature, rain, wind, or whether to bring a jacket or umbrella. Never guess the weather. Leave place empty for the user's home; fill it only when they ask about a different city.",
   "parameters":{"type":"OBJECT","properties":{
     "when":{"type":"STRING","enum":["now","today","tomorrow","week"]},
     "place":{"type":"STRING","description":"Other city, like 'Denver' or 'Paris, France'. Empty for home."}},
     "required":["when"]}},)JSON";
