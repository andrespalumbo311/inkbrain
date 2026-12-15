#pragma once

#include <cctype>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace inkbrain {

struct AgendaItem {
  std::string timeStr;
  std::string text;
  bool isTask = false;
  bool checked = false;
};

inline std::string trim_copy(std::string_view s) {
  size_t b = 0;
  while (b < s.size() && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
  size_t e = s.size();
  while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
  return std::string(s.substr(b, e - b));
}

inline void replace_all_inplace(std::string& s, std::string_view from, std::string_view to) {
  if (from.empty()) return;
  size_t pos = 0;
  while ((pos = s.find(from, pos)) != std::string::npos) {
    s.replace(pos, from.size(), to);
    pos += to.size();
  }
}

inline std::string clean_inline_md_std(std::string s) {
  // Strip inline HTML comments (<!-- ... -->)
  size_t cstart = 0;
  while ((cstart = s.find("<!--", cstart)) != std::string::npos) {
    size_t cend = s.find("-->", cstart + 4);
    if (cend == std::string::npos) {
      s.erase(cstart);
      break;
    }
    s.erase(cstart, (cend + 3) - cstart);
  }
  replace_all_inplace(s, "**", "");
  replace_all_inplace(s, "__", "");
  replace_all_inplace(s, "[[", "[");
  replace_all_inplace(s, "]]", "]");
  // Strip trailing Vikunja task ID markers like " [#42]"
  s = trim_copy(s);
  if (s.size() >= 4 && s.back() == ']') {
    const size_t pos = s.rfind("[#");
    if (pos != std::string::npos && pos + 2 < s.size() - 1) {
      bool all_digits = true;
      for (size_t k = pos + 2; k < s.size() - 1; ++k) {
        if (!std::isdigit(static_cast<unsigned char>(s[k]))) {
          all_digits = false;
          break;
        }
      }
      if (all_digits) {
        s = trim_copy(std::string_view(s).substr(0, pos));
      }
    }
  }
  return s;
}

inline size_t skip_yaml_frontmatter(const std::vector<std::string>& lines) {
  if (lines.empty()) return 0;
  if (trim_copy(lines[0]) != "---") return 0;
  for (size_t k = 1; k < lines.size(); ++k) {
    if (trim_copy(lines[k]) == "---") {
      return k + 1;
    }
  }
  return 0;
}

inline bool toggle_markdown_checkbox(std::string& line) {
  size_t i = 0;
  while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
  if (i + 5 > line.size()) return false;
  if ((line[i] == '-' || line[i] == '*') && line[i + 1] == ' ' &&
      line[i + 2] == '[' && line[i + 4] == ']') {
    if (line[i + 3] == ' ') {
      line[i + 3] = 'x';
      return true;
    }
    if (line[i + 3] == 'x' || line[i + 3] == 'X') {
      line[i + 3] = ' ';
      return true;
    }
  }
  return false;
}

inline std::string extract_speaker_cand_id(std::string_view line) {
  const size_t cp = line.find("(`Cand_");
  if (cp == std::string_view::npos) return {};
  const size_t ce = line.find('`', cp + 2);
  if (ce == std::string_view::npos || ce <= cp + 2) return {};
  return std::string(line.substr(cp + 2, ce - (cp + 2)));
}

inline bool starts_with_sv(std::string_view s, std::string_view prefix) {
  return s.size() >= prefix.size() && s.substr(0, prefix.size()) == prefix;
}

inline std::vector<AgendaItem> parse_agenda_preview(const std::vector<std::string>& lines,
                                                    size_t maxItems = 5) {
  std::vector<AgendaItem> out;
  out.reserve(maxItems);
  size_t i = skip_yaml_frontmatter(lines);
  for (; i < lines.size() && out.size() < maxItems; ++i) {
    std::string ln = trim_copy(lines[i]);
    if (ln.empty() || ln[0] == '#') continue;

    AgendaItem item;
    if (starts_with_sv(ln, "- [ ] ") || starts_with_sv(ln, "- [x] ") ||
        starts_with_sv(ln, "- [X] ")) {
      item.isTask = true;
      item.checked = !starts_with_sv(ln, "- [ ] ");
      item.text = clean_inline_md_std(ln.substr(6));
    } else {
      if (starts_with_sv(ln, "- ") || starts_with_sv(ln, "* ")) {
        ln = trim_copy(std::string_view(ln).substr(2));
      }
      if (ln.size() >= 5 &&
          std::isdigit(static_cast<unsigned char>(ln[0])) &&
          std::isdigit(static_cast<unsigned char>(ln[1])) &&
          ln[2] == ':' &&
          std::isdigit(static_cast<unsigned char>(ln[3])) &&
          std::isdigit(static_cast<unsigned char>(ln[4]))) {
        item.timeStr = ln.substr(0, 5);
        std::string rest = trim_copy(std::string_view(ln).substr(5));
        if (!rest.empty() && (rest[0] == '-' || rest[0] == ':')) {
          rest = trim_copy(std::string_view(rest).substr(1));
        }
        item.text = clean_inline_md_std(std::move(rest));
      } else {
        item.text = clean_inline_md_std(std::move(ln));
      }
    }
    if (!item.text.empty()) {
      out.push_back(std::move(item));
    }
  }
  return out;
}

inline std::string strip_vault_prefix(std::string_view fullPath,
                                      std::string_view vaultRoot = "/vault") {
  if (fullPath.size() > vaultRoot.size() &&
      starts_with_sv(fullPath, vaultRoot) &&
      fullPath[vaultRoot.size()] == '/') {
    return std::string(fullPath.substr(vaultRoot.size() + 1));
  }
  return std::string(fullPath);
}

inline std::string vault_display_dir_label(std::string_view currentDir,
                                           std::string_view vaultRoot = "/vault") {
  if (currentDir == vaultRoot) return "/Notes";
  if (currentDir.size() > vaultRoot.size() &&
      starts_with_sv(currentDir, vaultRoot) &&
      currentDir[vaultRoot.size()] == '/') {
    return "/" + std::string(currentDir.substr(vaultRoot.size() + 1));
  }
  return std::string(currentDir);
}

inline bool is_newest_first_vault_dir(std::string_view dirPath) {
  return dirPath.find("00_Risposte") != std::string_view::npos ||
         dirPath.find("01_VoiceNotes") != std::string_view::npos ||
         dirPath.find("04_Daily") != std::string_view::npos;
}

}  // namespace inkbrain
