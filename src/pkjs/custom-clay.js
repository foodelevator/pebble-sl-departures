module.exports = function() {
  var clayConfig = this;

  clayConfig.on(clayConfig.EVENTS.AFTER_BUILD, function() {
    var storageItem = clayConfig.getItemByMessageKey("routes");
    var savedItem = clayConfig.getItemById("saved-routes");
    var queryItem = clayConfig.getItemById("stop-query");
    var searchButton = clayConfig.getItemById("search-stops");
    var statusItem = clayConfig.getItemById("search-status");
    var stopSelect = clayConfig.getItemById("stop-results");
    var routeSelect = clayConfig.getItemById("route-options");
    var addButton = clayConfig.getItemById("add-route");
    var sites = null;
    var searchResults = [];
    var selectedSite = null;
    var routeOptions = [];
    var routes = [];

    storageItem.hide();
    statusItem.hide();
    stopSelect.hide();
    routeSelect.hide();
    addButton.hide();

    try {
      routes = JSON.parse(storageItem.get() || "[]");
      if (!Array.isArray(routes)) {
        routes = [];
      }
    } catch (error) {
      routes = [];
    }

    function escapeHtml(value) {
      return String(value)
        .replace(/&/g, "&amp;")
        .replace(/</g, "&lt;")
        .replace(/>/g, "&gt;")
        .replace(/\"/g, "&quot;");
    }

    function routeKey(route) {
      return route.siteId + "|" + route.line + "|" +
        route.directionCode + "|" + route.direction;
    }

    function saveRoutes() {
      storageItem.set(JSON.stringify(routes));
    }

    function renderRoutes() {
      if (routes.length === 0) {
        savedItem.set("No routes saved.");
        return;
      }

      var html = "";
      routes.forEach(function(route, index) {
        if (index > 0) {
          html += "<br>";
        }
        html += "<strong>" + escapeHtml(route.line) + " · " +
          escapeHtml(route.stopName) + "</strong><br>→ " +
          escapeHtml(route.direction) + "<br>" +
          "<button type=\"button\" data-remove=\"" + index +
          "\">Remove</button><br>";
      });
      savedItem.set(html);
    }

    function setStatus(message) {
      if (message) {
        statusItem.set(escapeHtml(message));
        statusItem.show();
      } else {
        statusItem.hide();
      }
    }

    function setSelectOptions(item, options, placeholder) {
      var select = item.$manipulatorTarget[0];
      select.innerHTML = "";

      if (placeholder) {
        var placeholderOption = document.createElement("option");
        placeholderOption.value = "";
        placeholderOption.textContent = placeholder;
        select.appendChild(placeholderOption);
      }

      options.forEach(function(option, index) {
        var element = document.createElement("option");
        element.value = String(index);
        element.textContent = option.label;
        select.appendChild(element);
      });

      select.value = placeholder ? "" : "0";
      item.$element.select(".value").set(
        "innerHTML",
        select.options.length > 0 ? select.options[select.selectedIndex].textContent : ""
      );
      item.show();
    }

    function requestJson(url, callback) {
      var xhr = new XMLHttpRequest();
      xhr.open("GET", url, true);
      xhr.timeout = 20000;
      xhr.onload = function() {
        if (xhr.status < 200 || xhr.status >= 300) {
          callback(new Error("HTTP " + xhr.status));
          return;
        }

        try {
          callback(null, JSON.parse(xhr.responseText));
        } catch (error) {
          callback(error);
        }
      };
      xhr.onerror = function() {
        callback(new Error("Network error"));
      };
      xhr.ontimeout = function() {
        callback(new Error("Request timed out"));
      };
      xhr.send();
    }

    function findStops() {
      var query = queryItem.get().trim();
      selectedSite = null;
      routeOptions = [];
      stopSelect.hide();
      routeSelect.hide();
      addButton.hide();

      if (query.length < 2) {
        setStatus("Enter at least two characters.");
        return;
      }

      function filterSites() {
        var needle = query.toLocaleLowerCase();
        searchResults = sites.filter(function(site) {
          return site.name && site.name.toLocaleLowerCase().indexOf(needle) !== -1;
        }).slice(0, 20);

        if (searchResults.length === 0) {
          setStatus("No matching stops.");
          return;
        }

        setStatus("");
        setSelectOptions(stopSelect, searchResults.map(function(site) {
          return {
            label: site.name + (site.note ? " — " + site.note : "")
          };
        }), "Choose a stop");
      }

      if (sites) {
        filterSites();
        return;
      }

      setStatus("Loading stops…");
      requestJson("https://transport.integration.sl.se/v1/sites", function(error, response) {
        if (error || !Array.isArray(response)) {
          setStatus("Could not load stops from SL.");
          return;
        }

        sites = response;
        filterSites();
      });
    }

    function selectSite() {
      var index = Number(stopSelect.get());
      if (stopSelect.get() === "" || !searchResults[index]) {
        return;
      }

      selectedSite = searchResults[index];
      routeOptions = [];
      routeSelect.hide();
      addButton.hide();
      setStatus("Loading lines and directions…");

      requestJson(
        "https://transport.integration.sl.se/v1/sites/" + selectedSite.id +
          "/departures?forecast=1200",
        function(error, response) {
          if (error || !response || !Array.isArray(response.departures)) {
            setStatus("Could not load lines and directions from SL.");
            return;
          }

          var seen = {};
          response.departures.forEach(function(departure) {
            if (!departure.line || !departure.line.designation ||
                departure.direction_code === undefined || !departure.direction) {
              return;
            }

            var option = {
              line: String(departure.line.designation),
              directionCode: Number(departure.direction_code),
              direction: String(departure.direction)
            };
            var key = option.line + "|" + option.directionCode + "|" + option.direction;
            if (!seen[key]) {
              seen[key] = true;
              routeOptions.push(option);
            }
          });

          routeOptions.sort(function(a, b) {
            var lineOrder = a.line.localeCompare(b.line);
            return lineOrder || a.direction.localeCompare(b.direction);
          });

          if (routeOptions.length === 0) {
            setStatus("No upcoming lines and directions found for this stop.");
            return;
          }

          setStatus("");
          setSelectOptions(routeSelect, routeOptions.map(function(option) {
            return {
              label: option.line + " · " + option.direction
            };
          }));
          addButton.show();
        }
      );
    }

    function addRoute() {
      var option = routeOptions[Number(routeSelect.get())];
      if (!selectedSite || !option) {
        return;
      }

      var route = {
        siteId: Number(selectedSite.id),
        stopName: String(selectedSite.name),
        lat: Number(selectedSite.lat),
        lon: Number(selectedSite.lon),
        line: option.line,
        directionCode: option.directionCode,
        direction: option.direction
      };
      var duplicate = routes.some(function(existing) {
        return routeKey(existing) === routeKey(route);
      });

      if (duplicate) {
        setStatus("That route is already saved.");
        return;
      }

      routes.push(route);
      saveRoutes();
      renderRoutes();
      queryItem.set("");
      stopSelect.hide();
      routeSelect.hide();
      addButton.hide();
      setStatus("Route added.");
    }

    searchButton.on("click", findStops);
    stopSelect.on("change", selectSite);
    addButton.on("click", addRoute);

    savedItem.$manipulatorTarget[0].addEventListener("click", function(event) {
      var removeIndex = event.target.getAttribute("data-remove");
      if (removeIndex === null) {
        return;
      }

      routes.splice(Number(removeIndex), 1);
      saveRoutes();
      renderRoutes();
      setStatus("Route removed.");
    });

    saveRoutes();
    renderRoutes();
  });
};
