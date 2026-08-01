module.exports = [
  {
    type: "heading",
    defaultValue: "SL departures",
    size: 1
  },
  {
    type: "text",
    defaultValue: "Choose the stop, line, and direction combinations available on your watch."
  },
  {
    type: "section",
    items: [
      {
        type: "heading",
        defaultValue: "Saved routes"
      },
      {
        type: "input",
        id: "routes-storage",
        messageKey: "routes",
        defaultValue: "[]"
      },
      {
        type: "text",
        id: "saved-routes",
        defaultValue: "No routes saved."
      }
    ]
  },
  {
    type: "section",
    items: [
      {
        type: "heading",
        defaultValue: "Add a route"
      },
      {
        type: "input",
        id: "stop-query",
        label: "Stop name",
        attributes: {
          type: "search",
          placeholder: "Rökubbsgatan"
        }
      },
      {
        type: "button",
        id: "search-stops",
        defaultValue: "Search stops",
        primary: true
      },
      {
        type: "text",
        id: "search-status",
        defaultValue: ""
      },
      {
        type: "select",
        id: "stop-results",
        label: "Stop",
        options: []
      },
      {
        type: "select",
        id: "route-options",
        label: "Line and direction",
        options: []
      },
      {
        type: "button",
        id: "add-route",
        defaultValue: "Add route",
        primary: true
      }
    ]
  },
  {
    type: "submit",
    defaultValue: "Save routes"
  }
];
