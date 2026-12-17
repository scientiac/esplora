#include <Arduino.h>
#include <painlessMesh.h>

// All nodes in the same mesh must use the same prefix and password
#define MESH_PREFIX "sixsense"
#define MESH_PASSWORD "123"
#define MESH_PORT 5555

Scheduler scheduler;
painlessMesh mesh;

// Called whenever another ESP32 in the mesh sends a broadcast message
void onMessageReceived(uint32_t senderId, String &msg) {
  Serial.printf("[Mesh from %u]: %s\n", senderId, msg.c_str());
}

// Called whenever a new ESP32 joins the mesh
void onNewNode(uint32_t nodeId) {
  Serial.printf("[Mesh] Node %u joined\n", nodeId);
}

void setup() {
  Serial.begin(115200);
  delay(500);

  mesh.setDebugMsgTypes(ERROR | STARTUP);
  mesh.init(MESH_PREFIX, MESH_PASSWORD, &scheduler, MESH_PORT);

  mesh.onReceive(&onMessageReceived);
  mesh.onNewConnection(&onNewNode);

  Serial.printf("Started mesh node %u. Type a message and press Enter to send:\n",
                mesh.getNodeId());
}
-f send_on_enter
void loop() {
  // Keeps the mesh alive and processes incoming/outgoing packets
  mesh.update();

  // Read any line typed into Serial and send it to all nodes in the mesh
  if (Serial.available() > 0) {
    String line = Serial.readStringUntil('\n');
    line.trim();
    if (line.length() > 0) {
      mesh.sendBroadcast(line);
      Serial.printf("[Sent to mesh]: %s\n", line.c_str());
    }
  }
}
