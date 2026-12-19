#include "library.h"

#include <windows.h>

#include <algorithm>
#include <cwctype>
#include <fstream>
#include <sstream>

#include "util.h"

namespace ovl {
namespace {

std::wstring Lower(std::wstring s) {
  std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
  return s;
}

std::string JsonEscape(const std::string& s) {
  std::string out;
  for (unsigned char c : s) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          char buf[8];
          snprintf(buf, sizeof(buf), "\\u%04x", c);
          out += buf;
        } else {
          out += static_cast<char>(c);
        }
    }
  }
  return out;
}

// Minimal parser for the file this class writes: an array of flat objects
// whose values are strings or non-negative integers.
class Parser {
 public:
  explicit Parser(const std::string& s) : s_(s) {}

  bool ParseEntries(std::vector<LibraryEntry>* out) {
    Ws();
    if (!Eat('[')) return false;
    Ws();
    if (Eat(']')) return true;
    for (;;) {
      LibraryEntry e;
      if (!ParseObject(&e)) return false;
      if (!e.path.empty()) out->push_back(std::move(e));
      Ws();
      if (Eat(',')) continue;
      return Eat(']');
    }
  }

 private:
  bool ParseObject(LibraryEntry* e) {
    Ws();
    if (!Eat('{')) return false;
    Ws();
    if (Eat('}')) return true;
    for (;;) {
      Ws();
      std::string key;
      if (!ParseString(&key)) return false;
      Ws();
      if (!Eat(':')) return false;
      Ws();
      if (Peek() == '"') {
        std::string value;
        if (!ParseString(&value)) return false;
        if (key == "path") e->path = Utf8ToWide(value);
        else if (key == "title") e->title = Utf8ToWide(value);
      } else {
        uint64_t n = 0;
        bool any = false;
        while (pos_ < s_.size() && isdigit(static_cast<unsigned char>(s_[pos_]))) {
          n = n * 10 + (s_[pos_++] - '0');
          any = true;
        }
        if (!any) return false;
        if (key == "size") e->size = n;
      }
      Ws();
      if (Eat(',')) continue;
      return Eat('}');
    }
  }

  bool ParseString(std::string* out) {
    if (!Eat('"')) return false;
    while (pos_ < s_.size()) {
      char c = s_[pos_++];
      if (c == '"') return true;
      if (c != '\\') { *out += c; continue; }
      if (pos_ >= s_.size()) return false;
      char esc = s_[pos_++];
      switch (esc) {
        case 'n': *out += '\n'; break;
        case 'r': *out += '\r'; break;
        case 't': *out += '\t'; break;
        case 'b': *out += '\b'; break;
        case 'f': *out += '\f'; break;
        case 'u': {
          if (pos_ + 4 > s_.size()) return false;
          unsigned cp = static_cast<unsigned>(std::stoul(s_.substr(pos_, 4), nullptr, 16));
          pos_ += 4;
          std::wstring w(1, static_cast<wchar_t>(cp));
          *out += WideToUtf8(w);
          break;
        }
        default: *out += esc;
      }
    }
    return false;
  }

  void Ws() { while (pos_ < s_.size() && isspace(static_cast<unsigned char>(s_[pos_]))) ++pos_; }
  char Peek() const { return pos_ < s_.size() ? s_[pos_] : '\0'; }
  bool Eat(char c) {
    if (Peek() != c) return false;
    ++pos_;
    return true;
  }

  const std::string& s_;
  size_t pos_ = 0;
};

}  // namespace

Library::Library(std::wstring storePath) : store_(std::move(storePath)) {}

bool Library::Load(std::wstring* error) {
  entries_.clear();
  std::ifstream in(store_, std::ios::binary);
  if (!in) return true;  // No library yet.
  std::stringstream ss;
  ss << in.rdbuf();
  std::string text = ss.str();
  if (text.size() >= 3 && text.compare(0, 3, "\xEF\xBB\xBF") == 0) text.erase(0, 3);
  Parser parser(text);
  if (!parser.ParseEntries(&entries_)) {
    entries_.clear();
    if (error) *error = L"library.json could not be read; starting with an empty library.";
    return false;
  }
  return true;
}

bool Library::Save(std::wstring* error) const {
  std::string json = "[\n";
  for (size_t i = 0; i < entries_.size(); ++i) {
    const auto& e = entries_[i];
    json += "  {\"path\": \"" + JsonEscape(WideToUtf8(e.path)) + "\", \"title\": \"" +
            JsonEscape(WideToUtf8(e.title)) + "\", \"size\": " + std::to_string(e.size) + "}";
    json += i + 1 < entries_.size() ? ",\n" : "\n";
  }
  json += "]\n";
  std::wstring temp = store_ + L".tmp";
  {
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    if (!out || !out.write(json.data(), static_cast<std::streamsize>(json.size()))) {
      if (error) *error = L"Could not write " + store_;
      return false;
    }
  }
  if (!MoveFileExW(temp.c_str(), store_.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    if (error) *error = L"Could not save " + store_;
    return false;
  }
  return true;
}

bool Library::IsVideoExtension(const std::wstring& path) {
  auto dot = path.find_last_of(L'.');
  if (dot == std::wstring::npos) return false;
  std::wstring ext = Lower(path.substr(dot));
  for (const wchar_t* ok : {L".mp4", L".mkv", L".webm", L".mov", L".avi", L".m4v"})
    if (ext == ok) return true;
  return false;
}

const wchar_t* Library::DialogFilter() {
  return L"Videos (*.mp4;*.mkv;*.webm;*.mov;*.avi;*.m4v)\0*.mp4;*.mkv;*.webm;*.mov;*.avi;*.m4v\0All files\0*.*\0";
}

bool Library::Import(const std::wstring& rawPath, std::wstring* reason) {
  wchar_t full[MAX_PATH * 4];
  DWORD n = GetFullPathNameW(rawPath.c_str(), static_cast<DWORD>(std::size(full)), full, nullptr);
  std::wstring path = (n > 0 && n < std::size(full)) ? std::wstring(full) : rawPath;

  if (!IsVideoExtension(path)) {
    if (reason) *reason = L"Not a supported video type (MP4, MKV, WebM, MOV, AVI, M4V).";
    return false;
  }
  WIN32_FILE_ATTRIBUTE_DATA attr{};
  if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &attr) ||
      (attr.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
    if (reason) *reason = L"File not found.";
    return false;
  }
  std::wstring lowered = Lower(path);
  for (const auto& e : entries_) {
    if (Lower(e.path) == lowered) {
      if (reason) *reason = L"Already in the library.";
      return false;
    }
  }
  LibraryEntry entry;
  entry.path = path;
  auto slash = path.find_last_of(L"\\/");
  std::wstring name = slash == std::wstring::npos ? path : path.substr(slash + 1);
  auto dot = name.find_last_of(L'.');
  entry.title = dot == std::wstring::npos ? name : name.substr(0, dot);
  entry.size = (static_cast<uint64_t>(attr.nFileSizeHigh) << 32) | attr.nFileSizeLow;
  entries_.push_back(std::move(entry));
  return true;
}

void Library::Remove(size_t index) {
  if (index < entries_.size()) entries_.erase(entries_.begin() + static_cast<std::ptrdiff_t>(index));
}

std::vector<size_t> Library::Search(const std::wstring& query) const {
  std::vector<size_t> out;
  std::wstring q = Lower(query);
  for (size_t i = 0; i < entries_.size(); ++i)
    if (q.empty() || Lower(entries_[i].title).find(q) != std::wstring::npos) out.push_back(i);
  return out;
}

}  // namespace ovl
