var Clay = require("@rebble/clay");
var clayConfig = require("./clay-config");
var customClay = require("./custom-clay");

var MAX_DEPARTURES = 3;
var REFRESH_INTERVAL_MS = 60 * 1000;
var LOCATION_TIMEOUT_MS = 10 * 1000;
var LOCATION_MAX_AGE_MS = 5 * 60 * 1000;
var STOCKHOLM_LONGITUDE_SCALE = 0.51;
var ROUTES_STORAGE_KEY = "sl-routes";

var clay = new Clay(clayConfig, customClay, { autoHandleEvents: false });
var refreshTimer = null;
var currentRequest = null;
var routes = [];
var activeRouteIndex = 0;

function sendMessage(message) {
  Pebble.sendAppMessage(message, function() {
    console.log("Sent message to watch");
  }, function(error) {
    console.log("Could not send message to watch: " + JSON.stringify(error));
  });
}

function normalizeRoutes(value) {
  if (!Array.isArray(value)) {
    return [];
  }

  return value.filter(function(route) {
    return route && Number.isFinite(Number(route.siteId)) &&
      typeof route.stopName === "string" && route.stopName.length > 0 &&
      typeof route.line === "string" && route.line.length > 0 &&
      Number.isFinite(Number(route.directionCode)) &&
      typeof route.direction === "string" && route.direction.length > 0;
  }).map(function(route) {
    var normalized = {
      siteId: Number(route.siteId),
      stopName: route.stopName,
      line: route.line,
      directionCode: Number(route.directionCode),
      direction: route.direction
    };
    var lat = Number(route.lat);
    var lon = Number(route.lon);

    if (route.lat !== undefined && route.lat !== null && route.lat !== "" &&
        route.lon !== undefined && route.lon !== null && route.lon !== "" &&
        Number.isFinite(lat) && lat >= -90 && lat <= 90 &&
        Number.isFinite(lon) && lon >= -180 && lon <= 180) {
      normalized.lat = lat;
      normalized.lon = lon;
    }

    return normalized;
  });
}

function loadRoutes() {
  try {
    return normalizeRoutes(JSON.parse(localStorage.getItem(ROUTES_STORAGE_KEY) || "[]"));
  } catch (error) {
    console.log("Could not load routes: " + error);
    return [];
  }
}

function saveRoutes(value) {
  routes = normalizeRoutes(value);
  activeRouteIndex = 0;
  localStorage.setItem(ROUTES_STORAGE_KEY, JSON.stringify(routes));
}

function activeRoute() {
  return routes[activeRouteIndex] || null;
}

function routeMessage(route, values) {
  values = values || {};
  values.line = route ? route.line : "";
  values.route = route ? route.stopName + "\n→ " + route.direction : "No routes configured";
  values.route_index = route ? activeRouteIndex : 0;
  values.route_count = routes.length;
  return values;
}

function showEmptyState() {
  if (currentRequest) {
    currentRequest.abort();
    currentRequest = null;
  }

  sendMessage(routeMessage(null, { status: "Add routes in\nthe phone app" }));
}

function lastSundayOfMonth(year, month) {
  var lastDay = new Date(Date.UTC(year, month + 1, 0));
  return lastDay.getUTCDate() - lastDay.getUTCDay();
}

// Return Stockholm's UTC offset for a local wall-clock time. Doing this
// explicitly matters in the emulator and on phones configured for another
// timezone. Swedish summer time runs from the last Sunday in March through
// the last Sunday in October.
function stockholmOffsetHours(year, month, day, hour) {
  var inSummerTime = false;

  if (month > 2 && month < 9) {
    inSummerTime = true;
  } else if (month === 2) {
    var marchChange = lastSundayOfMonth(year, 2);
    inSummerTime = day > marchChange || (day === marchChange && hour >= 3);
  } else if (month === 9) {
    var octoberChange = lastSundayOfMonth(year, 9);
    inSummerTime = day < octoberChange || (day === octoberChange && hour < 3);
  }

  return inSummerTime ? 2 : 1;
}

// SL timestamps have no timezone suffix but represent Stockholm wall-clock
// time. Convert them to an absolute instant before calculating the countdown.
function parseSlTime(value) {
  var match = /^(\d{4})-(\d{2})-(\d{2})T(\d{2}):(\d{2}):(\d{2})/.exec(value || "");
  if (!match) {
    return null;
  }

  var year = Number(match[1]);
  var month = Number(match[2]) - 1;
  var day = Number(match[3]);
  var hour = Number(match[4]);
  var utc = Date.UTC(year, month, day, hour, Number(match[5]), Number(match[6]));
  return new Date(utc - stockholmOffsetHours(year, month, day, hour) * 60 * 60 * 1000);
}

function formatDeparture(departure, now) {
  var expected = parseSlTime(departure.expected);
  if (!expected) {
    return null;
  }

  var minutes = Math.max(0, Math.ceil((expected.getTime() - now.getTime()) / 60000));
  var time = departure.expected.substring(11, 16);
  return time + " (" + minutes + " min)";
}

function fetchDepartures() {
  var route = activeRoute();
  if (!route) {
    showEmptyState();
    return;
  }

  if (currentRequest) {
    currentRequest.abort();
  }

  var xhr = new XMLHttpRequest();
  currentRequest = xhr;
  var url = "https://transport.integration.sl.se/v1/sites/" + route.siteId + "/departures";

  xhr.open("GET", url, true);
  xhr.timeout = 15000;
  xhr.onload = function() {
    if (currentRequest !== xhr) {
      return;
    }
    currentRequest = null;

    if (xhr.status < 200 || xhr.status >= 300) {
      sendMessage(routeMessage(route, { status: "SL error (HTTP " + xhr.status + ")" }));
      return;
    }

    try {
      var response = JSON.parse(xhr.responseText);
      var matching = (response.departures || []).filter(function(departure) {
        return departure.line &&
          String(departure.line.designation) === route.line &&
          Number(departure.direction_code) === route.directionCode &&
          String(departure.direction) === route.direction &&
          departure.expected;
      });

      matching.sort(function(a, b) {
        return parseSlTime(a.expected).getTime() - parseSlTime(b.expected).getTime();
      });

      var now = new Date();
      var lines = matching.slice(0, MAX_DEPARTURES).map(function(departure) {
        return formatDeparture(departure, now);
      }).filter(function(line) {
        return line !== null;
      });

      if (lines.length === 0) {
        sendMessage(routeMessage(route, { status: "No upcoming departures" }));
      } else {
        // Deliberately derive both values from `expected`; SL's `display` field
        // alternates between a clock time and a countdown and is not used.
        sendMessage(routeMessage(route, { departures: lines.join("\n") }));
      }
    } catch (error) {
      console.log("Could not parse SL response: " + error);
      sendMessage(routeMessage(route, { status: "Invalid response from SL" }));
    }
  };

  xhr.onerror = function() {
    if (currentRequest !== xhr) {
      return;
    }
    currentRequest = null;
    sendMessage(routeMessage(route, { status: "Could not reach SL" }));
  };

  xhr.ontimeout = function() {
    if (currentRequest !== xhr) {
      return;
    }
    currentRequest = null;
    sendMessage(routeMessage(route, { status: "SL request timed out" }));
  };

  xhr.send();
}

function changeRoute(offset) {
  if (routes.length === 0) {
    showEmptyState();
    return;
  }

  var nextRouteIndex = activeRouteIndex + offset;
  if (nextRouteIndex < 0 || nextRouteIndex >= routes.length) {
    return;
  }

  activeRouteIndex = nextRouteIndex;
  fetchDepartures();
}

function distanceScore(lat, lon, route) {
  var latDelta = route.lat - lat;
  var lonDelta = (route.lon - lon) * STOCKHOLM_LONGITUDE_SCALE;

  return latDelta * latDelta + lonDelta * lonDelta;
}

function selectClosestRoute(callback) {
  var hasRouteCoordinates = routes.some(function(route) {
    return Number.isFinite(route.lat) && Number.isFinite(route.lon);
  });

  if (!hasRouteCoordinates || typeof navigator === "undefined" ||
      !navigator.geolocation) {
    callback();
    return;
  }

  navigator.geolocation.getCurrentPosition(function(position) {
    var lat = Number(position.coords.latitude);
    var lon = Number(position.coords.longitude);
    var closestIndex = -1;
    var closestScore = Infinity;

    if (Number.isFinite(lat) && Number.isFinite(lon)) {
      routes.forEach(function(route, index) {
        if (!Number.isFinite(route.lat) || !Number.isFinite(route.lon)) {
          return;
        }

        var score = distanceScore(lat, lon, route);
        if (score < closestScore) {
          closestScore = score;
          closestIndex = index;
        }
      });
    }

    if (closestIndex !== -1) {
      activeRouteIndex = closestIndex;
      console.log("Selected closest configured stop: " + routes[closestIndex].stopName);
    }
    callback();
  }, function(error) {
    console.log("Could not get phone location: " + error.code + " " + error.message);
    callback();
  }, {
    enableHighAccuracy: true,
    maximumAge: LOCATION_MAX_AGE_MS,
    timeout: LOCATION_TIMEOUT_MS
  });
}

Pebble.addEventListener("ready", function() {
  console.log("PebbleKit JS ready");
  routes = loadRoutes();
  selectClosestRoute(fetchDepartures);
  refreshTimer = setInterval(fetchDepartures, REFRESH_INTERVAL_MS);
});

Pebble.addEventListener("appmessage", function(event) {
  if (event.payload.refresh !== undefined) {
    fetchDepartures();
  } else if (event.payload.navigate !== undefined) {
    changeRoute(Number(event.payload.navigate));
  }
});

Pebble.addEventListener("showConfiguration", function() {
  clay.setSettings("routes", JSON.stringify(routes));

  Pebble.openURL(clay.generateUrl());
});

Pebble.addEventListener("webviewclosed", function(event) {
  if (!event || !event.response) {
    return;
  }

  try {
    var settings = clay.getSettings(event.response, false);
    var serializedRoutes = settings.routes && settings.routes.value;
    saveRoutes(JSON.parse(serializedRoutes || "[]"));
    selectClosestRoute(fetchDepartures);
  } catch (error) {
    console.log("Could not save routes: " + error);
  }
});
