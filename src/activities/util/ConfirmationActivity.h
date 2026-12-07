#pragma once
#include <functional>
#include <string>

#include "activities/Activity.h"
#include "components/OptionPopup.h"

class ConfirmationActivity : public Activity {
 private:
  // Input data
  std::string heading;
  std::string body;
  std::string cancelLabel;
  std::string confirmLabel;

  OptionPopup confirmPopup;

 public:
  // No timers or background work while idle: long idle light sleep is safe.
  bool allowsLongIdleSleep() const override { return true; }
  ConfirmationActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const std::string& heading,
                       const std::string& body, const std::string& cancelLabel = {},
                       const std::string& confirmLabel = {});

  void onEnter() override;
  void loop() override;
  void render(RenderLock&& lock) override;
};
