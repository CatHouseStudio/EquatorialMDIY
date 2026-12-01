#pragma once
#include <ESPAsyncWebServer.h>
#include <ElegantOTA.h>
#include "SerialMessage.hpp"
#include "SpiffsService.hpp"
#include "WiFiApSta.hpp"
#include "CelestialPositioning.hpp"
// #include "GPSInfo.hpp"
#include "CelestialStepper.hpp"
#include "I2CWorker.hpp"
// #include "MagneticDeclination.hpp"
static AsyncWebServer server(80);
static AsyncWebSocket ws("/ws");
unsigned long ota_progress_millis = 0;
volatile bool ota_in_progress = false;

class LoggingMiddleware : public AsyncMiddleware
{
public:
	void run(AsyncWebServerRequest *request, ArMiddlewareNext next) override
	{
		// Collect basic request metadata
		String method = request->methodToString();
		String url = request->url();
		String clientIP = request->client()->remoteIP().toString();
		uint8_t version = request->version();
		unsigned long start = millis();
		// Log request timestamp
		unsigned long ms = millis();
		unsigned long sec = ms / 1000;
		unsigned long min = sec / 60;
		unsigned long hour = min / 60;
		Serial0_Printf("[%02lu:%02lu:%02lu.%03lu]  [REQ] %s %s from %s HTTP/1.%d\n", hour % 24, min % 60, sec % 60, ms % 1000, method.c_str(), url.c_str(), clientIP.c_str(), version);

		// Invoke next middleware or final route handler
		next();

		// Log response status code and elapsed duration after handler returns
		unsigned long duration = millis() - start;
		ms = millis();
		sec = ms / 1000;
		min = sec / 60;
		hour = min / 60;
		if (request->getResponse() != nullptr)
		{
			int code = request->getResponse()->code();
			Serial0_Printf("[%02lu:%02lu:%02lu.%03lu]  [RES] %s -> %d in %lums\n", hour % 24, min % 60, sec % 60, ms % 1000, url.c_str(), code, duration);
		}
		else
		{
			Serial0_Printf("[%02lu:%02lu:%02lu.%03lu]  [RES] %s -> unknown response in %lums\n", hour % 24, min % 60, sec % 60, ms % 1000, url.c_str(), duration);
		}
	}
};

void onOTAStart();
void onOTAProgress(size_t current, size_t final);
void onOTAEnd(bool success);

void WebServerEvent();
// Server Socket API
void handleWsEvent(AsyncWebSocket *server, AsyncWebSocketClient *client, AwsEventType type, void *arg, uint8_t *data, size_t len);
void handleWsJson(AsyncWebSocketClient *client, uint8_t *data, size_t len);
// Server API events
// HTTP_GET
void handleGetStatus(AsyncWebServerRequest *request);		// GET http://localhost:3000/api/get_status
void handleGetAPConfig(AsyncWebServerRequest *request);		// GET http://localhost:3000/api/get_ap_config
void handleGetRatioConfig(AsyncWebServerRequest *request);	// GET http://localhost:3000/api/get_ratio_config
void handleGetTiltFusion(AsyncWebServerRequest *request);	// GET http://localhost:3000/api/get_TiltFusion
void handleGetSystemStatus(AsyncWebServerRequest *request); // GET http://localhost:3000/api/get_SystemStatus
void handleStartTracking(AsyncWebServerRequest *request);	// GET http://localhost:3000/api/start_tracking
void handleStopMoving(AsyncWebServerRequest *request);		// GET http://localhost:3000/api/stop_moving
void handleGetMotorStatus(AsyncWebServerRequest *request);	// GET http://localhost:3000/api/get_motot_status

//!! API document Need fix!!
void handleGetChipDiagnostics(AsyncWebServerRequest *request); // GET http://localhost:3000/api/get_ChipDiagnostics
void handleGetEfuseMac(AsyncWebServerRequest *request);		   // GET http://localhost:3000/api/get_EfuseMac
// HTTP_POST
void handleSetAPConfig(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total);			  // POST http://localhost:3000/api/set_ap_config
void handleSetRatioConfig(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total);		  // POST http://localhost:3000/api/set_ratio_config
void handlePluseToTarget(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total);		  // POST http://localhost:3000/api/pluse_to_target
void handleSetCurrentMotorPostion(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total); // POST http://localhost:3000/api/set_current_motor_position

void onOTAStart()
{
	ota_in_progress = true;
	ota_progress_millis = millis();
	// Log when OTA has started
	Serial0_Println("OTA update started!");
	// <Add your own code here>
}

void onOTAProgress(size_t current, size_t final)
{
	// Log every 1 second
	if (millis() - ota_progress_millis > 1000)
	{
		ota_progress_millis = millis();
		Serial0_Printf("OTA Progress Current: %u bytes, Final: %u bytes\n", current, final);
	}
}

void onOTAEnd(bool success)
{
	ota_in_progress = false;
	// Log when OTA has finished
	if (success)
	{
		Serial0_Println("OTA update finished successfully!");
	}
	else
	{
		Serial0_Println("There was an error during OTA update!");
	}
	// <Add your own code here>
}

/*
	You can use the way to enable spa
	Click the PIO icon at the left side bar. The project tasks should open.
	Select env:esp32doit-devkit-v1 (it may be slightly different depending on the board you’re using).
	Expand the Platform menu.
	Select Build Filesystem Image.
	Finally, click Upload Filesystem Image.
*/
void WebServerEvent()
{
	Serial0_Println("registering Web Server Event");
	server.addMiddleware(new LoggingMiddleware());
	// Route to load static resource
	server.on("/", HTTP_GET, [](AsyncWebServerRequest *request)
			  { request->send(SPIFFS, "/index.html", "text/html"); });
	// Route to load style.css file
	//! you must set the right name
	server.on("/main.equatorial.css", HTTP_GET, [](AsyncWebServerRequest *request)
			  { request->send(SPIFFS, "/main.equatorial.css", "text/css"); });
	server.on("/main.equatorial.js", HTTP_GET, [](AsyncWebServerRequest *request)
			  { request->send(SPIFFS, "/main.equatorial.js", "application/javascript"); });
	server.on("/asset-manifest.json", HTTP_GET, [](AsyncWebServerRequest *request)
			  { request->send(SPIFFS, "/asset-manifest.json", "application/json"); });
	// Get Status
	server.on("/api/get_status", HTTP_GET, handleGetStatus);
	// Get AP Config
	server.on("/api/get_ap_config", HTTP_GET, handleGetAPConfig);
	// Get Ratio Config
	server.on("/api/get_ratio_config", HTTP_GET, handleGetRatioConfig);
	// Get TiltFusion MPU6050
	server.on("/api/get_TiltFusion", HTTP_GET, handleGetTiltFusion);
	// Get System Status
	server.on("/get_SystemStatus", HTTP_GET, handleGetSystemStatus);
	// Start Tracking
	server.on("/api/start_tracking", HTTP_GET, handleStartTracking);
	// Stop Moving
	server.on("/api/stop_moving", HTTP_GET, handleStopMoving);
	// Get Motor Status
	server.on("/api/get_motor_status", HTTP_GET, handleGetMotorStatus);

	// Get EfuseMac
	server.on("/get_EfuseMac", HTTP_GET, handleGetEfuseMac);
	// Get Chip Diagnostics
	server.on("/get_ChipDiagnostics", HTTP_GET, handleGetChipDiagnostics);

	// Register POST API
	server.on("/api/set_ap_config", HTTP_POST, [](AsyncWebServerRequest *request) {}, NULL, handleSetAPConfig);
	server.on("/api/set_ratio_config", HTTP_POST, [](AsyncWebServerRequest *request) {}, NULL, handleSetRatioConfig);
	server.on("/api/pluse_to_target", HTTP_POST, [](AsyncWebServerRequest *request) {}, NULL, handlePluseToTarget);
	server.on("/api/set_current_motor_position", HTTP_POST, [](AsyncWebServerRequest *request) {}, NULL, handleSetCurrentMotorPostion);

	Serial0_Println("register Web Server Event Finished!");
}

// WebSocket /ws
void handleWsEvent(AsyncWebSocket *server, AsyncWebSocketClient *client, AwsEventType type, void *arg, uint8_t *data, size_t len)
{
	if (type == WS_EVT_CONNECT)
	{
		Serial0_Printf("WS client connected: %u\n", client->id());
		JsonDocument respJson;
		respJson["status"] = "OK";
		String response;
		serializeJson(respJson, response);
		client->text(response);
	}
	if (type == WS_EVT_DISCONNECT)
	{
		Serial0_Printf("WS client disconnected: %u\n", client->id());
		return;
	}
	if (type == WS_EVT_DATA)
	{
		AwsFrameInfo *info = (AwsFrameInfo *)arg;
		// Reject fragmented frames directly; parsing partial frames can read out of bounds
		if (!(info->final && info->index == 0 && info->len == len && info->opcode == WS_TEXT))
		{
			client->text("Fragmented WS frame not supported");
			return;
		}

		handleWsJson(client, data, len);
		return;
	}
}
// WebSocket /ws
void handleWsJson(AsyncWebSocketClient *client, uint8_t *data, size_t len)
{
	JsonDocument reqJson;
	DeserializationError reqJsonerror = deserializeJson(reqJson, data, len);
	if (reqJsonerror)
	{
		client->text("Invalid JSON");
		return;
	}
	// analyze json to use specific handler .....
	/*
		so
		many
		codes
	*/
	JsonDocument respJson;
	respJson["status"] = "Websocket Json Response";
	String response;
	serializeJson(respJson, response);
	client->text(response);
}

// HTTP_GET
void handleGetStatus(AsyncWebServerRequest *request) // GET /api/get_status
{
	JsonDocument respJson;
	respJson["current_ra_steps"] = Get_Stepper_RA_Position();
	respJson["current_dec_steps"] = Get_Stepper_DEC_Position();
	respJson["stepmotor_status"]["RA"] = Get_Stepper_RA_StateStr();
	respJson["stepmotor_status"]["DEC"] = Get_Stepper_DEC_StateStr();
	respJson["tracking"] = (Get_Stepper_RA_State() == STEPPER_TRACKING);
	respJson["ota_in_progress"] = ota_in_progress;

	String response;
	serializeJson(respJson, response);
	request->send(200, "application/json", response);
}
void handleGetAPConfig(AsyncWebServerRequest *request) // GET http://localhost:3000/get_config
{
	JsonDocument configJson;
	bool ok = ReadJsonFromFile(fs_path_config, configJson);
	if (ok)
	{
		// make resp json object
		JsonDocument respJson;
		respJson["ssid"] = configJson["ssid"];
		respJson["pwd"] = configJson["pwd"];
		String response;
		serializeJson(respJson, response);
		request->send(200, "application/json", response);
	}
	else
	{
		request->send(400, "text/plain", "Invalid JSON on SPIFFS");
		return;
	}
}
void handleGetRatioConfig(AsyncWebServerRequest *request) // GET http://localhost:3000/api/get_ratio_config
{
	request->send(500, "application/json", "API Deprecated!!!");
}
void handleGetTiltFusion(AsyncWebServerRequest *request) // GET http://localhost:3000/api/get_TiltFusion
{
	MPUResult mpuResult;
	if (GetLatestMPU(mpuResult))
	{
		JsonDocument respJson;
		respJson["roll"] = mpuResult.roll;
		respJson["pitch"] = mpuResult.pitch;
		respJson["ztilt"] = mpuResult.ztilt;
		String response;
		serializeJson(respJson, response);
		request->send(200, "application/json", response);
	}
	else // This should not happen.....
	{
		request->send(503, "text/plain", "No MPU data");
	}
}
void handleGetSystemStatus(AsyncWebServerRequest *request) // GET http://localhost:3000/api/get_SystemStatus
{
	JsonDocument respJson;

	// System Uptime
	respJson["uptime_ms"] = millis();

	// Usage of heap
	respJson["heap"]["total_bytes"] = ESP.getHeapSize();
	respJson["heap"]["free_bytes"] = ESP.getFreeHeap();
	respJson["heap"]["min_free_bytes"] = esp_get_minimum_free_heap_size();

	//  RTOS Tick and Number of task
	respJson["rtos"]["tick_rate_hz"] = configTICK_RATE_HZ;
	respJson["rtos"]["task_count"] = uxTaskGetNumberOfTasks();

	// Stack Status of Each Task
	/*
	!Warning Builtin Precompiled ESP-IDF NOT Support!
	Enable these flags under build_flags in platformio.ini
		-DconfigGENERATE_RUN_TIME_STATS=1
		-DconfigUSE_STATS_FORMATTING_FUNCTIONS=1
		-DconfigUSE_TRACE_FACILITY=1
	*/
	// UBaseType_t taskCount = uxTaskGetNumberOfTasks();
	// TaskStatus_t *status_array = (TaskStatus_t *)pvPortMalloc(taskCount * sizeof(TaskStatus_t));
	// if (status_array)
	// {
	// 	taskCount = uxTaskGetSystemState(status_array, taskCount, NULL);
	// 	JsonArray taskArr = respJson["tasks"].to<JsonArray>();

	// 	for (UBaseType_t i = 0; i < taskCount; i++)
	// 	{
	// 		JsonObject taskObj = taskArr.add<JsonObject>();
	// 		taskObj["name"] = status_array[i].pcTaskName;
	// 		taskObj["stack_remaining_bytes"] = status_array[i].usStackHighWaterMark * sizeof(StackType_t);
	// 		taskObj["priority"] = status_array[i].uxCurrentPriority;
	// 	}
	// 	vPortFree(status_array);
	// }

	// CPU Time status
	/*
	!Warning Builtin Precompiled ESP-IDF NOT Support!
	Enable these flags under build_flags in platformio.ini
		-DconfigGENERATE_RUN_TIME_STATS=1
		-DconfigUSE_STATS_FORMATTING_FUNCTIONS=1
		-DconfigUSE_TRACE_FACILITY=1
	*/

	// #if (configGENERATE_RUN_TIME_STATS == 1)
	// 	char *stats_buffer = (char *)pvPortMalloc(1024);
	// 	if (stats_buffer)
	// 	{
	// 		vTaskGetRunTimeStats(stats_buffer);
	// 		respJson["rtos"]["runtime_stats"] = stats_buffer;
	// 		vPortFree(stats_buffer);
	// 	}
	// 	else
	// 	{
	// 		respJson["rtos"]["runtime_stats"] = "malloc failed";
	// 	}
	// #else
	// 	respJson["rtos"]["runtime_stats"] = "disabled";
	// #endif

	String response;
	serializeJson(respJson, response);
	request->send(200, "application/json", response);
}
void handleStartTracking(AsyncWebServerRequest *request) // GET /api/start_tracking[?delay_us=50000]
{
	if (ota_in_progress)
	{
		request->send(409, "text/plain", "OTA in progress");
		return;
	}

	uint32_t delay_us = Stepper_RA_TrackingHalfPeriodUs;
	if (request->hasParam("delay_us"))
	{
		uint32_t parsed = (uint32_t)request->getParam("delay_us")->value().toInt();
		if (parsed > 0)
		{
			delay_us = parsed;
		}
	}

	JsonDocument respJson;
	String response;
	if (!Stepper_RA_StartTracking(delay_us))
	{
		respJson["status"] = "busy";
		respJson["RA"] = Get_Stepper_RA_StateStr();
		serializeJson(respJson, response);
		request->send(409, "application/json", response);
		return;
	}

	respJson["status"] = "tracking";
	respJson["RA"] = "tracking";
	respJson["delay_us"] = delay_us;
	serializeJson(respJson, response);
	request->send(200, "application/json", response);
}
void handleStopMoving(AsyncWebServerRequest *request) // GET /api/stop_moving
{
	Stepper_RA_Stop();
	Stepper_DEC_Stop();
	JsonDocument respJson;
	respJson["status"] = "stopped";
	String response;
	serializeJson(respJson, response);
	request->send(200, "application/json", response);
}
void handleGetMotorStatus(AsyncWebServerRequest *request) // GET /api/get_motor_status
{
	JsonDocument respJson;
	respJson["RA"]["position"] = Get_Stepper_RA_Position();
	respJson["RA"]["status"] = Get_Stepper_RA_StateStr();
	respJson["RA"]["running"] = Is_Stepper_RA_running();
	respJson["DEC"]["position"] = Get_Stepper_DEC_Position();
	respJson["DEC"]["status"] = Get_Stepper_DEC_StateStr();
	respJson["DEC"]["running"] = Is_Stepper_DEC_running();

	String response;
	serializeJson(respJson, response);
	request->send(200, "application/json", response);
}

void handleGetEfuseMac(AsyncWebServerRequest *request) // GET http://localhost:3000/api/get_EfuseMac
{
	uint64_t chipId = ESP.getEfuseMac();
	char chipIdStr[17];
	sprintf(chipIdStr, "%012llX", chipId);
	JsonDocument respJson;
	respJson["EfuseMac"] = chipIdStr;
	String response;
	serializeJson(respJson, response);
	request->send(200, "application/json", response);
}
void handleGetChipDiagnostics(AsyncWebServerRequest *request) // GET http://localhost:3000/api/get_ChipDiagnostics
{
	JsonDocument respJson;
	respJson["chip"]["model"] = ESP.getChipModel();
	respJson["chip"]["cores"] = ESP.getChipCores();
	respJson["chip"]["revision"] = ESP.getChipRevision();
	respJson["chip"]["psram"] = ESP.getPsramSize();
	respJson["clock"]["cpu_mhz"] = ESP.getCpuFreqMHz();
	respJson["flash"]["size_mb"] = ESP.getFlashChipSize() / (1024 * 1024);
	String response;
	serializeJson(respJson, response);
	request->send(200, "application/json", response);
}
// HTTP_POST
void handleSetAPConfig(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) // POST http://localhost:3000/api/set_ap_config
{
	// check req json validation
	JsonDocument reqJson;
	DeserializationError reqJsonerror = deserializeJson(reqJson, data, len);
	if (reqJsonerror)
	{
		request->send(400, "text/plain", "Invalid JSON");
		return;
	}
	else
	{
		String ap_ssid = reqJson["ssid"] | "";
		String ap_pwd = reqJson["pwd"] | "";
		JsonDocument respJson;
		String response;
		if (ap_ssid.isEmpty() || ap_ssid.length() > 32)
		{
			request->send(400, "text/plain", "ap_ssid must be 1~32 chars!");
		}
		else if (!ap_pwd.isEmpty() && (ap_pwd.length() < 8 || ap_pwd.length() > 63))
		{
			request->send(400, "text/plain", "password must be 8~63 chars, or empty for open AP");
		}
		else
		{
			//! Warning: never setting ssid as empty string
			if (!WriteJsonToFile(fs_path_config, reqJson))
			{
				request->send(500, "text/plain", "Failed to save AP config");
				return;
			}
			// make resp json object
			respJson["status"] = "OK";
			serializeJson(respJson, response);
			request->send(200, "application/json", response);
			// Defer AP reboot so the HTTP 200 response can finish transmitting first
			WiFi_AP_ScheduleReboot(ap_ssid, ap_pwd);
		}
	}
}
void handleSetRatioConfig(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) // POST http://localhost:3000/api/set_ratio_config
{
	request->send(500, "application/json", "API Deprecated!!!");
}
void handlePluseToTarget(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) // POST http://localhost:3000/api/pluse_to_target
{
	// Block motor motion during OTA: writing flash while driving motors is unsafe and pointless
	if (ota_in_progress)
	{
		request->send(409, "application/json", "OTA in progress");
		return;
	}
	// check req json validation
	JsonDocument reqJson;
	DeserializationError reqJsonerror = deserializeJson(reqJson, data, len);
	if (reqJsonerror)
	{
		request->send(400, "text/plain", "Invalid JSON");
		return;
	}

	uint32_t ra_step = reqJson["RA"]["steps"];	 // 114514
	uint32_t ra_dir = reqJson["RA"]["dir"];		 // 0
	uint32_t dec_step = reqJson["DEC"]["steps"]; // 1145
	uint32_t dec_dir = reqJson["DEC"]["dir"];	 // 1
	bool tracking = reqJson["tracking"];		 // true
	// Optional sidereal tracking half-step period in us; falls back to config default when omitted or 0
	uint32_t tracking_delay_us = reqJson["tracking_delay_us"] | Stepper_RA_TrackingHalfPeriodUs;
	if (tracking_delay_us == 0)
	{
		tracking_delay_us = Stepper_RA_TrackingHalfPeriodUs;
	}
	// Only 0 (DIR_WORK) and 1 (DIR_INIT) are valid direction values.
	// Reject out-of-range values before casting to enum; stop is handled via /api/stop_moving.
	if (ra_dir > 1 || dec_dir > 1)
	{
		request->send(400, "text/plain", "dir must be 0 (work) or 1 (init)");
		return;
	}

	const bool ra_requested = (ra_step > 0 || tracking);
	const bool dec_requested = (dec_step > 0);
	if (!ra_requested && !dec_requested)
	{
		request->send(400, "text/plain", "No motion requested");
		return;
	}

	MoveCommand cmd_RA = {
		.action = ACTION_POSITION,
		.dir = static_cast<StepperDirection>(ra_dir),
		.pulse_count = ra_step,
		.delay_us = tracking_delay_us,
		.tracking = tracking};
	MoveCommand cmd_DEC = {
		.action = ACTION_POSITION,
		.dir = static_cast<StepperDirection>(dec_dir),
		.pulse_count = dec_step,
		.delay_us = Stepper_DEC_StepHalfPeriodUs,
		.tracking = false}; // DEC never uses sidereal tracking mode

	// Dispatch only axes that actually have motion requested; keep both axes independent
	const bool ra_ok = ra_requested ? Stepper_RA_SendCommand(cmd_RA) : false;
	const bool dec_ok = dec_requested ? Stepper_DEC_SendCommand(cmd_DEC) : false;

	JsonDocument respJson;
	String response;
	respJson["status"] = (ra_ok || dec_ok) ? "moving" : "busy";
	respJson["RA"] = ra_requested ? (ra_ok ? "moving" : "busy") : Get_Stepper_RA_StateStr();
	respJson["DEC"] = dec_requested ? (dec_ok ? "moving" : "busy") : Get_Stepper_DEC_StateStr();
	serializeJson(respJson, response);
	request->send((ra_ok || dec_ok) ? 200 : 409, "application/json", response);
}
void handleSetCurrentMotorPostion(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) // POST /api/set_current_motor_position
{
	if (ota_in_progress)
	{
		request->send(409, "text/plain", "OTA in progress");
		return;
	}

	JsonDocument reqJson;
	DeserializationError reqJsonerror = deserializeJson(reqJson, data, len);
	if (reqJsonerror)
	{
		request->send(400, "text/plain", "Invalid JSON");
		return;
	}

	const bool has_ra = reqJson["RA"].is<int32_t>();
	const bool has_dec = reqJson["DEC"].is<int32_t>();
	if (!has_ra && !has_dec)
	{
		request->send(400, "text/plain", "At least one integer field (RA or DEC) is required");
		return;
	}

	bool ra_ok = true;
	bool dec_ok = true;
	if (has_ra)
	{
		ra_ok = Set_Stepper_RA_Position(reqJson["RA"].as<int32_t>());
	}
	if (has_dec)
	{
		dec_ok = Set_Stepper_DEC_Position(reqJson["DEC"].as<int32_t>());
	}

	const bool all_ok = ra_ok && dec_ok;
	JsonDocument respJson;
	respJson["status"] = all_ok ? "OK" : "busy";
	respJson["RA"]["position"] = Get_Stepper_RA_Position();
	respJson["RA"]["updated"] = has_ra && ra_ok;
	respJson["DEC"]["position"] = Get_Stepper_DEC_Position();
	respJson["DEC"]["updated"] = has_dec && dec_ok;

	String response;
	serializeJson(respJson, response);
	request->send(all_ok ? 200 : 409, "application/json", response);
}