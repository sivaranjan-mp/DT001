// ─────────────────────────────────────────
//  NEXUS IOT — Express Server
//  Stores latest sensor data in memory
// ─────────────────────────────────────────

const express = require("express");
const cors = require("cors");

const app = express();
const PORT = 3000;

// ── Middleware ────────────────────────────
app.use(cors());            // Allow requests from any origin
app.use(express.json());    // Parse incoming JSON bodies

// ── In-memory store ───────────────────────
let sensorData = {
  temperature: null,
  humidity: null,
  aqi: null,
  light: null,
  timestamp: null,
};

// ── Routes ────────────────────────────────

// GET /data → return the latest sensor readings
app.get("/data", (req, res) => {
  if (sensorData.timestamp === null) {
    return res.status(404).json({
      success: false,
      message: "No sensor data received yet.",
    });
  }

  res.status(200).json({
    success: true,
    data: sensorData,
  });
});

// POST /data → receive and store new sensor readings
app.post("/data", (req, res) => {
  const { temperature, humidity, aqi, light } = req.body;

  // Basic validation — at least one field must be present
  if (
    temperature === undefined &&
    humidity === undefined &&
    aqi === undefined &&
    light === undefined
  ) {
    return res.status(400).json({
      success: false,
      message: "Request body must include at least one of: temperature, humidity, aqi, light.",
    });
  }

  // Update only the fields that were sent
  if (temperature !== undefined) sensorData.temperature = temperature;
  if (humidity    !== undefined) sensorData.humidity    = humidity;
  if (aqi         !== undefined) sensorData.aqi         = aqi;
  if (light       !== undefined) sensorData.light       = light;
  sensorData.timestamp = new Date().toISOString();

  console.log(`[${sensorData.timestamp}] Data received:`, sensorData);

  res.status(200).json({
    success: true,
    message: "Sensor data stored successfully.",
    data: sensorData,
  });
});

// 404 handler for unknown routes
app.use((req, res) => {
  res.status(404).json({
    success: false,
    message: `Route ${req.method} ${req.path} not found.`,
  });
});

// ── Start server ──────────────────────────
app.listen(PORT, () => {
  console.log(`\n🚀 NEXUS IOT Server running at http://localhost:${PORT}`);
  console.log(`   GET  http://localhost:${PORT}/data`);
  console.log(`   POST http://localhost:${PORT}/data\n`);
});
