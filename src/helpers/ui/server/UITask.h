#pragma once

#include <helpers/ui/BaseUITask.h>
#include <helpers/CommonCLI.h>

class MyMesh;

class UITask : public BaseUITask {
  unsigned long _next_read;
  int _prevBtnState;
  NodePrefs* _node_prefs;
  char _version_info[32];
  const char* _role_label;
#ifdef LOON_FIRMWARE
  MyMesh* _mesh = nullptr;
  const char* _firmware_version;
  const char* _build_date;
#endif
  unsigned long _powering_off_at = 0;
  unsigned long _started_at = 0;

protected:
  long renderCurrScreen() override;

public:
  UITask(mesh::MainBoard* board, DisplayDriver* display) : BaseUITask(board, display) { _next_read = 0; }
  void begin(NodePrefs* node_prefs, const char* build_date, const char* firmware_version, const char* role_lbl);

#ifdef LOON_FIRMWARE
  void begin(MyMesh* mesh, const char* build_date, const char* firmware_version, const char* role_lbl);
#endif
  void loop() override;
};
