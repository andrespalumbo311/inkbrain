#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace inkbrain {

inline constexpr size_t kMaxDismissedIds = 100;

struct ReminderRecord {
  std::string id;
  std::string title;
  int64_t eventTs = 0;
  int leadMin = 60;
};

struct ActiveNotification {
  bool isReplies = false;
  std::string id;
  std::string text;
};

struct ReminderEvalResult {
  std::vector<ActiveNotification> active;
  int64_t nextTriggerTs = 0;
};

inline void prune_dismissed_ids(std::vector<std::string>& dismissed,
                                size_t maxCount = kMaxDismissedIds) {
  if (dismissed.size() > maxCount) {
    dismissed.erase(dismissed.begin(),
                    dismissed.end() - static_cast<std::ptrdiff_t>(maxCount));
  }
}

inline bool add_dismissed_id(std::vector<std::string>& dismissed,
                             std::string_view id,
                             size_t maxCount = kMaxDismissedIds) {
  if (id.empty()) return false;
  for (const auto& existing : dismissed) {
    if (existing == id) return false;
  }
  dismissed.emplace_back(id);
  prune_dismissed_ids(dismissed, maxCount);
  return true;
}

inline ReminderEvalResult evaluate_reminders(const std::vector<ReminderRecord>& reminders,
                                             const std::vector<std::string>& dismissedIds,
                                             int64_t nowTs,
                                             int unreadRepliesCount) {
  ReminderEvalResult res;
  if (unreadRepliesCount > 0) {
    ActiveNotification n;
    n.isReplies = true;
    n.id = "_replies";
    n.text = std::to_string(unreadRepliesCount) +
             (unreadRepliesCount == 1 ? " Reply to read" : " Replies to read");
    res.active.push_back(std::move(n));
  }

  for (const auto& r : reminders) {
    bool dismissed = false;
    for (const auto& d : dismissedIds) {
      if (d == r.id) {
        dismissed = true;
        break;
      }
    }
    if (dismissed) continue;
    if (nowTs > 0 && r.eventTs + 3600 < nowTs) continue;

    const int64_t trigTs = r.eventTs - static_cast<int64_t>(r.leadMin) * 60;
    if (nowTs > 0 && nowTs >= trigTs) {
      ActiveNotification n;
      n.isReplies = false;
      n.id = r.id;
      n.text = r.title;
      res.active.push_back(std::move(n));
    } else if (nowTs > 0 && (res.nextTriggerTs == 0 || trigTs < res.nextTriggerTs)) {
      res.nextTriggerTs = trigTs;
    }
  }
  return res;
}

inline int clamp_notif_index(int currentIdx, size_t activeCount) {
  if (activeCount == 0) return 0;
  if (currentIdx < 0) return 0;
  if (currentIdx >= static_cast<int>(activeCount)) {
    return static_cast<int>(activeCount) - 1;
  }
  return currentIdx;
}

inline uint64_t compute_reminder_wakeup_sec(int64_t nowTs, int64_t nextTriggerTs) {
  if (nextTriggerTs <= 0 || nowTs <= 0 || nextTriggerTs <= nowTs) return 0;
  const int64_t diff = nextTriggerTs - nowTs;
  return static_cast<uint64_t>(std::max<int64_t>(10, diff));
}

}  // namespace inkbrain
