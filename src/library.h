#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ovl {

struct LibraryEntry {
  std::wstring path;   // absolute path
  std::wstring title;  // file name without extension
  uint64_t size = 0;   // bytes at import time
};

// Local video library. Records existing files; never copies, moves or deletes
// media. Persisted as JSON in library.json beside the executable.
class Library {
 public:
  explicit Library(std::wstring storePath);

  bool Load(std::wstring* error);
  bool Save(std::wstring* error) const;

  // Returns false with a reason if the file is rejected.
  bool Import(const std::wstring& path, std::wstring* reason);
  void Remove(size_t index);

  const std::vector<LibraryEntry>& Entries() const { return entries_; }

  // Indices of entries whose title contains |query| (case-insensitive).
  std::vector<size_t> Search(const std::wstring& query) const;

  static bool IsVideoExtension(const std::wstring& path);
  static const wchar_t* DialogFilter();

 private:
  std::wstring store_;
  std::vector<LibraryEntry> entries_;
};

}  // namespace ovl
