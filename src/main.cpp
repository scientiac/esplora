#include <Arduino.h>
#include <Preferences.h>
#include <painlessMesh.h>

// --- Mesh & Node Configuration ---
#define MESH_PREFIX "sixsense"
#define MESH_PASSWORD "12345678"
#define MESH_PORT 5555
#define DEFAULT_NODE_NAME "ESP_Node"
// ---------------------------------

Scheduler scheduler;
painlessMesh mesh;
Preferences prefs;

String username = DEFAULT_NODE_NAME;
String inputLine = "";

void saveUsername(const String& name) {
  username = name;
  prefs.begin("meshchat", false);
  prefs.putString("username", username);
  prefs.end();
}

void loadUsername() {
  prefs.begin("meshchat", true);
  username = prefs.getString("username", DEFAULT_NODE_NAME);
  prefs.end();
  username.trim();
  if (username.length() == 0) {
    username = DEFAULT_NODE_NAME;
  }
}

void onMessageReceived(uint32_t senderId, String& msg) {
  int sep = msg.indexOf(": ");
  if (sep > 0) {
    String senderName = msg.substring(0, sep);
    String body = msg.substring(sep + 2);
    Serial.printf("[%s (%lu)]: %s\n",
                  senderName.c_str(),
                  static_cast<unsigned long>(senderId),
                  body.c_str());
  } else {
    Serial.printf("[Node %lu]: %s\n",
                  static_cast<unsigned long>(senderId),
                  msg.c_str());
  }
}

void onNewNode(uint32_t nodeId) {
  Serial.printf("[Mesh] Node %lu joined\n", static_cast<unsigned long>(nodeId));
}

void handleLine(String line) {
  line.trim();
  if (line.length() == 0) return;

  if (line.startsWith("/nick ")) {
    String nextName = line.substring(6);
    nextName.trim();
    if (nextName.length() == 0 || nextName.length() > 24) {
      Serial.println("[System] Name must be 1-24 chars. Use: /nick <name>");
      return;
    }
    saveUsername(nextName);
    Serial.printf("[System] Name set to '%s'\n", username.c_str());
    return;
  }

  if (line == "/nick") {
    Serial.printf("[System] Current name: %s (use '/nick <name>' to change)\n",
                  username.c_str());
    return;
  }

  mesh.sendBroadcast(username + ": " + line);
  Serial.printf("[%s -> Mesh]: %s\n", username.c_str(), line.c_str());
}

void setup() {
  Serial.begin(115200);
  delay(500);

  loadUsername();

  mesh.setDebugMsgTypes(ERROR | STARTUP);
  mesh.init(MESH_PREFIX, MESH_PASSWORD, &scheduler, MESH_PORT);
  mesh.onReceive(&onMessageReceived);
  mesh.onNewConnection(&onNewNode);

  Serial.printf("Node %lu ready as '%s'. Type message or '/nick <name>'.\n",
                static_cast<unsigned long>(mesh.getNodeId()),
                username.c_str());
}

void loop() {
  mesh.update();

  while (Serial.available() > 0) {
    char c = static_cast<char>(Serial.read());
    if (c == '\r' || c == '\n') {
      if (inputLine.length() > 0) {
        handleLine(inputLine);
        inputLine = "";
      }
    } else if (inputLine.length() < 200) {
      inputLine += c;
    }
  }
}
