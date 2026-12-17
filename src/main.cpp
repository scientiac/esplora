#include <Arduino.h>
#include <Preferences.h>
#include <painlessMesh.h>

#define MESH_PREFIX "sixsense"
#define MESH_PASSWORD "12345678"
#define MESH_PORT 5555

Scheduler scheduler;
painlessMesh mesh;
Preferences prefs;

static String username = "ESP_Node";
static String inputBuffer = "";

// Optional lookup table for known peer IDs -> fallback names
struct KnownNode {
  uint32_t id;
  const char* name;
};

static const KnownNode KNOWN_NODES[] = {
  // { 1234567890UL, "DeskNode" },
};

static const char* fallbackNameForId(uint32_t id) {
  for (const auto& n : KNOWN_NODES) {
    if (n.id == id) {
      return n.name;
    }
  }
  return "Peer";
}

static void saveUsername(const String& nextName) {
  username = nextName;
  prefs.begin("meshchat", false);
  prefs.putString("username", username);
  prefs.end();
}

static void loadUsername() {
  prefs.begin("meshchat", true);
  username = prefs.getString("username", "ESP_Node");
  prefs.end();
  username.trim();
  if (username.length() == 0) {
    username = "ESP_Node";
  }
}

// Expected wire format: "<username>: <message>"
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
    Serial.printf("[%s (%lu)]: %s\n",
                  fallbackNameForId(senderId),
                  static_cast<unsigned long>(senderId),
                  msg.c_str());
  }
}

void onNewNode(uint32_t nodeId) {
  Serial.printf("[Mesh] Node %lu joined\n", static_cast<unsigned long>(nodeId));
}

static void handleSerialLine(String line) {
  line.trim();
  if (line.length() == 0) {
    return;
  }

  // Runtime command: /nick <new_name>
  if (line.startsWith("/nick ")) {
    String nextName = line.substring(6);
    nextName.trim();
    if (nextName.length() == 0 || nextName.length() > 24) {
      Serial.println("[System] Username must be 1 to 24 characters. Usage: /nick <name>");
      return;
    }
    saveUsername(nextName);
    Serial.printf("[System] Username updated to '%s' (saved in flash)\n", username.c_str());
    return;
  }

  if (line == "/nick") {
    Serial.printf("[System] Current username: %s (use '/nick <name>' to change)\n",
                  username.c_str());
    return;
  }

  String wireMsg = username + ": " + line;
  mesh.sendBroadcast(wireMsg);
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

  Serial.printf("Started node %lu as '%s'.\n",
                static_cast<unsigned long>(mesh.getNodeId()),
                username.c_str());
  Serial.println("Type a message and press Enter to send, or use '/nick <name>' to set username.");
}

void loop() {
  mesh.update();
  
  while (Serial.available() > 0) {
    char c = static_cast<char>(Serial.read());
    if (c == '\r' || c == '\n') {
      if (inputBuffer.length() > 0) {
        handleSerialLine(inputBuffer);
        inputBuffer = "";
      }
    } else if (inputBuffer.length() < 200) {
      inputBuffer += c;
    }
  }

}
