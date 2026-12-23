#pragma once

#include <Arduino.h>
#include <Mesh.h>
#include <RTClib.h>
#include <target.h>

#if defined(NRF52_PLATFORM) || defined(STM32_PLATFORM)
  #include <InternalFileSystem.h>
#elif defined(RP2040_PLATFORM)
  #include <LittleFS.h>
#elif defined(ESP32)
  #include <SPIFFS.h>
  using File = fs::File;
#if defined(LOON_FIRMWARE)
  #include <WiFi.h>
  #include <WiFiClientSecure.h>
#endif
#endif

#ifdef WITH_RS232_BRIDGE
#include "helpers/bridges/RS232Bridge.h"
#define WITH_BRIDGE
#endif

#ifdef WITH_ESPNOW_BRIDGE
#include "helpers/bridges/ESPNowBridge.h"
#define WITH_BRIDGE
#endif

#include <helpers/AdvertDataHelpers.h>
#include <helpers/ArduinoHelpers.h>
#include <helpers/ClientACL.h>
#include <helpers/ReplyEchoGuard.h>
#include <helpers/CommonCLI.h>
#include <helpers/IdentityStore.h>
#include <helpers/SimpleMeshTables.h>
#include <helpers/StaticPoolPacketManager.h>
#include <helpers/StatsFormatHelper.h>
#include <helpers/TxtDataHelpers.h>
#include <helpers/RegionMap.h>
#include <helpers/RoutingPolicy.h>
#include "RateLimiter.h"

#ifdef WITH_BRIDGE
extern AbstractBridge* bridge;
#endif

struct RepeaterStats {
  uint16_t batt_milli_volts;
  uint16_t curr_tx_queue_len;
  int16_t  noise_floor;
  int16_t  last_rssi;
  uint32_t n_packets_recv;
  uint32_t n_packets_sent;
  uint32_t total_air_time_secs;
  uint32_t total_up_time_secs;
  uint32_t n_sent_flood, n_sent_direct;
  uint32_t n_recv_flood, n_recv_direct;
  uint16_t err_events;                // was 'n_full_events'
  int16_t  last_snr;   // x 4
  uint16_t n_direct_dups, n_flood_dups;
  uint32_t total_rx_air_time_secs;
  uint32_t n_recv_errors;
};

struct NeighbourInfo {
  mesh::Identity id;
  uint32_t advert_timestamp;
  uint32_t heard_timestamp;
  int8_t snr; // multiplied by 4, user should divide to get float value
};

#ifndef FIRMWARE_BUILD_DATE
  #define FIRMWARE_BUILD_DATE   "3 Dec 2026"
#endif

#ifndef FIRMWARE_VERSION
  #define FIRMWARE_VERSION   "v1.19.0"
#endif

#define PACKET_LOG_FILE  "/packet_log"

class MyMesh : public mesh::Mesh, public CommonCLICallbacks {
  FILESYSTEM* _fs;
  uint32_t last_millis;
  uint64_t uptime_millis;
  unsigned long next_local_advert, next_flood_advert;
  bool _logging;
  NodePrefs _prefs;
  ClientACL  acl;
  ReplyEchoGuard _reply_echo;
  CommonCLI _cli;
  uint8_t reply_data[MAX_PACKET_PAYLOAD];
  uint8_t reply_path[MAX_PATH_SIZE];
  uint8_t reply_path_len;
  TransportKeyStore key_store;
  RegionMap region_map, temp_map;
  RegionEntry* load_stack[8];
  RegionEntry* recv_pkt_region;
  TransportKey default_scope;
  uint32_t last_read_time;
  RateLimiter discover_limiter, anon_limiter;
  uint32_t pending_discover_tag;
  unsigned long pending_discover_until;
  bool region_load_active;
  unsigned long dirty_contacts_expiry;
#ifdef LOON_FIRMWARE
  struct LoonPrefs {
    uint32_t magic;
    uint8_t version;
    uint8_t ping_public;
    uint8_t ping_test;
    uint8_t announce_public; // 0=off, 1=hourly, 2=daily
    uint8_t announce_test;
    uint8_t daily_hour;
    int16_t timezone_minutes;
    uint8_t busy_threshold;
    uint16_t max_busy_delay_secs;
    uint8_t help_test;
    uint8_t roll_test;
    uint8_t rps_test;
    char announcement_public_message[141];
    char announcement_test_message[141];
    uint32_t checksum;
  } loon_prefs;
  static const uint8_t LOON_FILTER_MAX_NAMES = 4;
  struct LoonFilterPrefs {
    uint32_t magic;
    uint8_t version;
    uint8_t enabled;
    uint8_t count;
    char names[LOON_FILTER_MAX_NAMES][32];
    uint32_t checksum;
  } loon_filter_prefs;
  const mesh::Packet* loon_filter_suppress_packet;
  uint32_t loon_filter_suppressed_count;
  mesh::GroupChannel loon_public_channel, loon_test_channel;
  bool loon_public_ready, loon_test_ready;
  unsigned long loon_next_public_announcement, loon_next_test_announcement;
  unsigned long loon_last_public_announcement, loon_last_test_announcement;
  unsigned long loon_next_rps3_throw;
  uint8_t loon_rps3_remaining;
  uint32_t loon_command_sender_hashes[8];
  unsigned long loon_command_sender_times[8];
  uint32_t loon_busy_sample_at, loon_busy_tx_at, loon_busy_rx_at;
  uint8_t loon_busy_percent;
  uint32_t loon_last_clock_epoch;
  unsigned long loon_last_clock_check_at;
  bool loon_clock_was_valid;

#if defined(ESP32)
  struct LoonWebhookPrefs {
    uint32_t magic;
    uint8_t version;
    char wifi_ssid[32];
    char wifi_password[64];
    char discord_webhook_url[192];
    char channel_name[40];
    // Uses bytes that were padding in v1, preserving existing stored webhook
    // configuration while making the new feature default to off.
    uint8_t path_enabled;
    uint8_t reserved[2];
    uint32_t checksum;
  } loon_webhook_prefs;
  static_assert(sizeof(LoonWebhookPrefs) == 340, "Webhook preferences must remain update-compatible");
  static_assert(offsetof(LoonWebhookPrefs, checksum) == 336,
                "Webhook preference checksum offset must remain stable");
  static const uint8_t LOON_WEBHOOK_BLACKLIST_SIZE = 8;
  struct LoonWebhookBlacklist {
    uint32_t magic;
    uint8_t version;
    uint8_t count;
    uint8_t reserved[2];
    char names[LOON_WEBHOOK_BLACKLIST_SIZE][40];
    uint32_t checksum;
  } loon_webhook_blacklist;
  static const uint8_t LOON_WEBHOOK_QUEUE_SIZE = 32;
  struct LoonWebhookItem {
    char sender[40];
    char body[320];
  } loon_webhook_queue[LOON_WEBHOOK_QUEUE_SIZE];
  mesh::GroupChannel loon_webhook_channel;
  bool loon_webhook_channel_ready;
  unsigned long loon_next_wifi_attempt_at, loon_next_webhook_attempt_at;
  uint8_t loon_webhook_head, loon_webhook_tail, loon_webhook_count;

  void resetLoonWebhookPrefs();
  void loadLoonWebhookPrefs();
  void saveLoonWebhookPrefs();
  uint32_t calcLoonWebhookPrefsChecksum() const;
  void resetLoonWebhookBlacklist();
  void loadLoonWebhookBlacklist();
  void saveLoonWebhookBlacklist();
  uint32_t calcLoonWebhookBlacklistChecksum() const;
  bool isLoonWebhookBlacklisted(const char* sender) const;
  void initLoonWebhookChannel();
  void initLoonWifi();
  bool isLoonWebhookChannel(const mesh::GroupChannel& channel) const;
  void queueLoonWebhook(const char* sender, const char* body);
  void queueLoonWebhookMessage(const mesh::GroupChannel& channel, const char* sender, const char* body,
                               const mesh::Packet* packet = NULL, const char* path_label = NULL);
  void pumpLoonWebhook();
#endif

  void initLoonChannels();
  void resetLoonPrefs();
  void loadLoonPrefs();
  void saveLoonPrefs();
  uint32_t calcLoonPrefsChecksum() const;
  void resetLoonFilterPrefs();
  void loadLoonFilterPrefs();
  void saveLoonFilterPrefs();
  bool matchesLoonFilterName(const char* sender) const;
  uint8_t calcLoonBusyPercent();
  uint32_t calcLoonBusyDelay(uint8_t busy) const;
  void checkLoonClock();
  void scheduleLoonAnnouncements();
  unsigned long nextLoonAnnouncement(uint8_t mode, unsigned long last_sent_at = 0) const;
  bool sendLoonAnnouncement(const mesh::GroupChannel& channel);
  void sendLoonReply(const mesh::GroupChannel& channel, const char* text);
  void sendLoonPing(const mesh::GroupChannel& channel, const char* sender, const mesh::Packet* packet);
  bool isLoonChannel(const mesh::GroupChannel& channel, bool& is_public) const;
#endif
#if MAX_NEIGHBOURS
  NeighbourInfo neighbours[MAX_NEIGHBOURS];
#endif
  CayenneLPP telemetry;
  unsigned long set_radio_at, revert_radio_at;
  float pending_freq;
  float pending_bw;
  uint8_t pending_sf;
  uint8_t pending_cr;
  int  matching_peer_indexes[MAX_CLIENTS];
#if defined(WITH_RS232_BRIDGE)
  RS232Bridge bridge;
#elif defined(WITH_ESPNOW_BRIDGE)
  ESPNowBridge bridge;
#endif

  void putNeighbour(const mesh::Identity& id, uint32_t timestamp, float snr);
  uint8_t handleLoginReq(const mesh::Identity& sender, const uint8_t* secret, uint32_t sender_timestamp, const uint8_t* data, bool is_flood);
  uint8_t handleAnonRegionsReq(const mesh::Identity& sender, uint32_t sender_timestamp, const uint8_t* data);
  uint8_t handleAnonOwnerReq(const mesh::Identity& sender, uint32_t sender_timestamp, const uint8_t* data);
  uint8_t handleAnonClockReq(const mesh::Identity& sender, uint32_t sender_timestamp, const uint8_t* data);
  int handleRequest(ClientInfo* sender, uint32_t sender_timestamp, uint8_t* payload, size_t payload_len);
  int handleRequest(ClientInfo *sender, uint32_t sender_timestamp, uint8_t req_type, uint8_t *payload, size_t payload_len);
  mesh::Packet* createSelfAdvert();

  File openAppend(const char* fname);
  bool isLooped(const mesh::Packet* packet, const uint8_t max_counters[]);
  bool telemHasChanged(ClientInfo* c);

protected:
  float getAirtimeBudgetFactor() const override {
    return _prefs.airtime_factor;
  }

  bool allowPacketForward(const mesh::Packet* packet) override;
  const char* getLogDateTime() override;
  void logRxRaw(float snr, float rssi, const uint8_t raw[], int len) override;

  void logRx(mesh::Packet* pkt, int len, float score) override;
  void logTx(mesh::Packet* pkt, int len) override;
  void logTxFail(mesh::Packet* pkt, int len) override;
  int calcRxDelay(float score, uint32_t air_time) const override;

  uint32_t getRetransmitDelay(const mesh::Packet* packet) override;
  uint32_t getDirectRetransmitDelay(const mesh::Packet* packet) override;

  int getInterferenceThreshold() const override {
    return _prefs.interference_threshold;
  }
  bool getCADEnabled() const override {
    return _prefs.cad_enabled;
  }
  int getAGCResetInterval() const override {
    return ((int)_prefs.agc_reset_interval) * 4000;   // milliseconds
  }
  uint8_t getExtraAckTransmitCount() const override {
    return _prefs.multi_acks;
  }

#if ENV_INCLUDE_GPS == 1
  void applyGpsPrefs() {
    if (sensors.getSettingByKey("gps_interval") != nullptr) {
      // gps_interval was introduced only for EnvironmentSensorManager
      // and has little interest ... kept only as a legacy
      char interval[11];
      snprintf(interval, sizeof(interval), "%lu", (unsigned long)_prefs.gps_interval);
      sensors.setSettingValue("gps_interval", interval);
    }
    _prefs.getGpsPrefs()->apply(sensors);
  }
#endif

  mesh::DispatcherAction onRecvPacket(mesh::Packet* pkt) override;

  void onAnonDataRecv(mesh::Packet* packet, const uint8_t* secret, const mesh::Identity& sender, uint8_t* data, size_t len) override;
  int searchPeersByHash(const uint8_t* hash) override;
  void getPeerSharedSecret(uint8_t* dest_secret, int peer_idx) override;
  void onAdvertRecv(mesh::Packet* packet, const mesh::Identity& id, uint32_t timestamp, const uint8_t* app_data, size_t app_data_len);
  void onPeerDataRecv(mesh::Packet* packet, uint8_t type, int sender_idx, const uint8_t* secret, uint8_t* data, size_t len) override;
#ifdef LOON_FIRMWARE
  int searchChannelsByHash(const uint8_t* hash, mesh::GroupChannel channels[], int max_matches) override;
  void onGroupDataRecv(mesh::Packet* packet, uint8_t type, const mesh::GroupChannel& channel, uint8_t* data, size_t len) override;
#endif
  bool onPeerPathRecv(mesh::Packet* packet, int sender_idx, const uint8_t* secret, uint8_t* path, uint8_t path_len, uint8_t extra_type, uint8_t* extra, uint8_t extra_len) override;
  void onControlDataRecv(mesh::Packet* packet) override;

  void sendFloodReply(mesh::Packet* packet, unsigned long delay_millis, uint8_t path_hash_size);

public:
  MyMesh(mesh::MainBoard& board, mesh::Radio& radio, mesh::MillisecondClock& ms, mesh::RNG& rng, mesh::RTCClock& rtc, mesh::MeshTables& tables);

  void begin(FILESYSTEM* fs);
  void sendNodeDiscoverReq();
  const char* getFirmwareVer() override { return FIRMWARE_VERSION; }
  const char* getBuildDate() override { return FIRMWARE_BUILD_DATE; }
  const char* getRole() override { return "repeater"; }
  const char* getNodeName() { return _prefs.node_name; }
  NodePrefs* getNodePrefs() {
    return &_prefs;
  }
#ifdef LOON_FIRMWARE
  uint64_t getUptimeSeconds() const { return uptime_millis / 1000ULL; }
  uint8_t getLoonBusyPercent() const { return loon_busy_percent; }
#endif
  bool isHiddenNode() const {
    return _prefs.advert_interval == 0 && _prefs.flood_advert_interval == 0;
  }
  void savePrefs() override {
    _cli.savePrefs(_fs);
  }

  void sendFloodScoped(const TransportKey& scope, mesh::Packet* pkt, uint32_t delay_millis, uint8_t path_hash_size);

  // CommonCLICallbacks
  void applyTempRadioParams(float freq, float bw, uint8_t sf, uint8_t cr, int timeout_mins) override;
  bool formatFileSystem() override;
  void sendSelfAdvertisement(int delay_millis, bool flood) override;
  void updateAdvertTimer() override;
  void updateFloodAdvertTimer() override;

  void setLoggingOn(bool enable) override { _logging = enable; }

  void eraseLogFile() override {
    _fs->remove(PACKET_LOG_FILE);
  }

  void dumpLogFile() override;
  void setTxPower(int8_t power_dbm) override;
  void formatNeighborsReply(char *reply) override;
  void removeNeighbor(const uint8_t* pubkey, int key_len) override;
  void formatStatsReply(char *reply) override;
  void formatRadioStatsReply(char *reply) override;
  void formatPacketStatsReply(char *reply) override;
  void startRegionsLoad() override;
  bool saveRegions() override;
  void onDefaultRegionChanged(const RegionEntry* r) override;

  mesh::LocalIdentity& getSelfId() override { return self_id; }

  void saveIdentity(const mesh::LocalIdentity& new_id) override;
  void clearStats() override;

  void handleCommand(uint32_t sender_timestamp, char* command, char* reply);
  void loop();

#if defined(WITH_BRIDGE)
  void setBridgeState(bool enable) override {
    if (enable == bridge.isRunning()) return;
    if (enable)
    {
      bridge.begin();
    }
    else 
    {
      bridge.end();
    }
  }

  void restartBridge() override {
    if (!bridge.isRunning()) return;
    bridge.end();
    bridge.begin();
  }
#endif

  // To check if there is pending work
  bool hasPendingWork() const;

  bool setRxBoostedGain(bool enable) override;

  #if defined(USE_LR2021)
  virtual bool configSideDetectors(const uint8_t sideDetSFs[], uint8_t num, float bw) override;
  #endif

};
