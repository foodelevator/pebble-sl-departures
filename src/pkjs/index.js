var SITE_ID = 1140; // Rökubbsgatan
var LINE = "1";
var DIRECTION_CODE = 1; // Stora Essingen
var MAX_DEPARTURES = 4;
var REFRESH_INTERVAL_MS = 60 * 1000;

var refreshTimer = null;
var requestInProgress = false;

function sendMessage(message) {
  Pebble.sendAppMessage(message, function() {
    console.log("Sent message to watch");
  }, function(error) {
    console.log("Could not send message to watch: " + JSON.stringify(error));
  });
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
  if (requestInProgress) {
    return;
  }

  requestInProgress = true;
  var xhr = new XMLHttpRequest();
  var url = "https://transport.integration.sl.se/v1/sites/" + SITE_ID + "/departures";

  xhr.open("GET", url, true);
  xhr.timeout = 15000;
  xhr.onload = function() {
    requestInProgress = false;

    if (xhr.status < 200 || xhr.status >= 300) {
      sendMessage({ status: "SL error (HTTP " + xhr.status + ")" });
      return;
    }

    try {
      var response = JSON.parse(xhr.responseText);
      var matching = (response.departures || []).filter(function(departure) {
        return departure.line &&
          String(departure.line.designation) === LINE &&
          Number(departure.direction_code) === DIRECTION_CODE &&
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
        sendMessage({ status: "No upcoming departures" });
      } else {
        // Deliberately derive both values from `expected`; SL's `display` field
        // alternates between a clock time and a countdown and is not used.
        sendMessage({ departures: lines.join("\n") });
      }
    } catch (error) {
      console.log("Could not parse SL response: " + error);
      sendMessage({ status: "Invalid response from SL" });
    }
  };

  xhr.onerror = function() {
    requestInProgress = false;
    sendMessage({ status: "Could not reach SL" });
  };

  xhr.ontimeout = function() {
    requestInProgress = false;
    sendMessage({ status: "SL request timed out" });
  };

  xhr.send();
}

Pebble.addEventListener("ready", function() {
  console.log("PebbleKit JS ready");
  fetchDepartures();
  refreshTimer = setInterval(fetchDepartures, REFRESH_INTERVAL_MS);
});

Pebble.addEventListener("appmessage", function(event) {
  if (event.payload.refresh !== undefined) {
    fetchDepartures();
  }
});
