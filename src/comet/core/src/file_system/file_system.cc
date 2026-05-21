// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "comet_core_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Header. /////////////////////////////////////////////////////////////////////
#include "comet/core/file_system/file_system.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <filesystem>
#include <memory>

#ifndef COMET_WINDOWS
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#endif  // !COMET_WINDOWS
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/file_system/file_system_label.h"
#include "comet/core/file_system/slash_helper.h"
#include "comet/core/hash/hash.h"
#include "comet/core/logger/logging.h"
#include "comet/core/memory/allocator/allocator.h"
#include "comet/core/memory/allocator/scratch_allocator.h"
#include "comet/core/type_trait.h"

namespace comet {
namespace {
constexpr usize kTmpPathRingCount{8};

tchar* GetSmallTmpPath() {
  thread_local tchar buffers[kTmpPathRingCount][kMaxPathLength]{};
  thread_local usize index{0};

  auto* buffer{buffers[index]};
  index = (index + 1) % kTmpPathRingCount;
  return buffer;
}

class TmpPathBuffer {
 public:
  explicit TmpPathBuffer(usize len) {
    if (len < kMaxPathLength) {
      data_ = GetSmallTmpPath();
      return;
    }

    allocator_ = &memory::GetScratchAllocator();
    data_ = allocator_->AllocateMany<tchar>(len + 1);
  }

  TmpPathBuffer(const TmpPathBuffer&) = delete;
  TmpPathBuffer& operator=(const TmpPathBuffer&) = delete;

  ~TmpPathBuffer() {
    if (allocator_ != nullptr) {
      allocator_->Deallocate(data_);
    }
  }

  tchar* GetData() const { return data_; }

 private:
  memory::Allocator* allocator_{nullptr};
  tchar* data_{nullptr};
};

#ifdef COMET_WINDOWS
void CopyWithNormalizedSlashes(CTStringView path, tchar* out_path) {
  const auto length{path.GetLength()};

  for (usize i{0}; i < length; ++i) {
    const auto c{path[i]};
    out_path[i] = c == COMET_TCHAR('\\') ? COMET_TCHAR('/') : c;
  }

  out_path[length] = COMET_TCHAR('\0');
}
#endif  // COMET_WINDOWS

class DirectoryWalker {
 public:
  DirectoryWalker(CTStringView root, DirectoryEntryFlags flags,
                  DirectoryEntryCallback callback, void* context)
      : path_{root.GetCTStr(), root.GetLength()},
        flags_{flags},
        callback_{callback},
        context_{context} {}

  bool Scan() {
    if (!IsDirectory(path_)) {
      return false;
    }

    return ScanDirectory();
  }

 private:
  bool ScanDirectory() {
#ifdef COMET_MSVC
    const auto length{path_.GetLength()};
    AppendPathComponent(path_, COMET_TCHAR("*"), kNativeSlash);
    MSVC_WIN32_FIND_DATA entry{};
    const auto handle{MSVC_FIND_FIRST_FILE(path_.GetCTStr(), &entry)};
    const auto error{handle == INVALID_HANDLE_VALUE ? GetLastError() : 0};
    path_.Resize(length);

    if (handle == INVALID_HANDLE_VALUE) {
      return error == ERROR_FILE_NOT_FOUND && IsDirectory(path_);
    }

    const std::unique_ptr<void, decltype(&FindClose)> directory{handle,
                                                                &FindClose};

    do {
      if (!Visit(entry.cFileName, [&entry](DirectoryEntryFlagBits& type) {
            type = ReadEntryType(entry);
            return true;
          })) {
        return false;
      }
    } while (MSVC_FIND_NEXT_FILE(directory.get(), &entry) != 0);

    return GetLastError() == ERROR_NO_MORE_FILES;
#else
    const auto close_directory{[](DIR* handle) { closedir(handle); }};
    const std::unique_ptr<DIR, decltype(close_directory)> directory{
        opendir(path_.GetCTStr()), close_directory};

    if (!directory) {
      return false;
    }

    for (;;) {
      errno = 0;
      const auto* entry{readdir(directory.get())};

      if (entry == nullptr) {
        return errno == 0;
      }

      if (!Visit(entry->d_name, [this](DirectoryEntryFlagBits& type) {
            return ReadEntryType(type);
          })) {
        return false;
      }
    }
#endif  // COMET_MSVC
  }

  template <typename GetEntryType>
  bool Visit(CTStringView name, GetEntryType get_entry_type) {
    if (name == kDotFolderName || name == kDotDotFolderName) {
      return true;
    }

    const auto path_length{path_.GetLength()};
    const auto relative_length{relative_path_.GetLength()};
    AppendPathComponent(path_, name, kNativeSlash);
    AppendPathComponent(relative_path_, name, COMET_TCHAR('/'));

    auto type{kDirectoryEntryFlagBitsNone};
    auto success{get_entry_type(type)};

    if (success && (flags_ & type) != 0) {
      callback_(path_, relative_path_, type, context_);
    }

    if (success && type == kDirectoryEntryFlagBitsDirectory) {
      success = ScanDirectory();
    }

    path_.Resize(path_length);
    relative_path_.Resize(relative_length);
    return success;
  }

#ifdef COMET_MSVC
  static DirectoryEntryFlagBits ReadEntryType(
      const MSVC_WIN32_FIND_DATA& entry) {
    if ((entry.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
      if (entry.dwReserved0 == IO_REPARSE_TAG_SYMLINK ||
          entry.dwReserved0 == IO_REPARSE_TAG_MOUNT_POINT) {
        return kDirectoryEntryFlagBitsLink;
      }

      return kDirectoryEntryFlagBitsNone;
    }

    if ((entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
      return kDirectoryEntryFlagBitsDirectory;
    }

    return (entry.dwFileAttributes & FILE_ATTRIBUTE_DEVICE) == 0
               ? kDirectoryEntryFlagBitsFile
               : kDirectoryEntryFlagBitsNone;
  }
#else
  bool ReadEntryType(DirectoryEntryFlagBits& type) const {
    struct stat status{};

    if (lstat(path_.GetCTStr(), &status) != 0) {
      return false;
    }

    if (S_ISDIR(status.st_mode)) {
      type = kDirectoryEntryFlagBitsDirectory;
    } else if (S_ISREG(status.st_mode)) {
      type = kDirectoryEntryFlagBitsFile;
    } else if (S_ISLNK(status.st_mode)) {
      type = kDirectoryEntryFlagBitsLink;
    }

    return true;
  }
#endif  // COMET_MSVC

  static void AppendPathComponent(TString& path, CTStringView component,
                                  tchar separator) {
    if (!path.IsEmpty() && !IsSlash(path.GetLast())) {
      path += separator;
    }

    path += component;
  }

  TString path_{};
  TString relative_path_{};
  DirectoryEntryFlags flags_{kDirectoryEntryFlagBitsNone};
  DirectoryEntryCallback callback_{nullptr};
  void* context_{nullptr};
};

const tchar* GetNextElementForRelativePath(const tchar*& cursor,
                                           const tchar* path_end) {
  auto is_dot{false};
  auto is_dot_dot{false};

  while (cursor < path_end) {
    tchar from_c{*cursor};

    if (IsSlash(from_c)) {
      ++cursor;

      if (is_dot_dot) {
        is_dot = false;
        is_dot_dot = false;
        // Do nothing, the dot-dot folder points to an already known name (the
        // previous one).
        continue;
      }

      if (is_dot) {
        is_dot = false;
        continue;
      }
    }

    if (is_dot_dot) {
      cursor -= kDotDotFolderName.GetLength();
    } else if (is_dot) {
      cursor -= kDotFolderName.GetLength();
    }

    return cursor;
  }

  return nullptr;
}
}  // namespace

bool OpenFileToWriteTo(CTStringView path, std::ofstream& out_file,
                       bool is_append, bool is_binary) {
  auto mode{std::ios::out};

  if (is_binary) {
    mode |= std::ios::binary;
  }

  if (!is_append) {
    mode |= std::ios::trunc;
  } else {
    mode |= std::ios::app;
  }

  out_file.open(path, mode);
  return true;
}

bool OpenFileToReadFrom(CTStringView path, std::ifstream& in_file,
                        bool is_at_end, bool is_binary) {
  try {
    // Weird case to keep MSVC happy.
#ifdef COMET_MSVC
    auto mode{static_cast<s32>(std::ios::in)};
#else
    auto mode{std::ios::in};
#endif  // COMET_MSVC

    if (is_binary) {
      mode |= std::ios::binary;
    }

    if (is_at_end) {
      mode |= std::ios::ate;
    }

    in_file.open(path, mode);
    return in_file.is_open();
  } catch (std::runtime_error& error) {
    COMET_LOG_ERROR(LoggerType::Core, "file_system::OpenFileToReadFrom",
                    "file open failed", "path", path, "reason", error.what());
    return false;
  }
}

void CloseFile(std::ofstream& file) { file.close(); }

bool WriteBinaryToFile(CTStringView path, const u8* buff, usize buff_len,
                       bool is_append) {
  std::ofstream file;

  if (!OpenFileToWriteTo(path, file, is_append)) {
    return false;
  }

  file.write(reinterpret_cast<const schar*>(buff), buff_len);
  CloseFile(file);
  return true;
}

bool ReadBinaryFromFile(CTStringView path, Array<u8>& buff) {
  std::ifstream input_stream;

  if (!OpenFileToReadFrom(path, input_stream, true, true)) {
    return false;
  }

  const auto file_size{input_stream.tellg()};
  buff.Resize(file_size);
  input_stream.seekg(0);
  input_stream.read(reinterpret_cast<schar*>(buff.GetData()), file_size);

  CloseFile(input_stream);
  return true;
}

void CloseFile(std::ifstream& file) { file.close(); }

bool WriteStrToFile(CTStringView path, const schar* buff, bool is_append) {
  auto mode{std::ios::binary | std::ios::out};

  if (!is_append) {
    mode |= std::ios::trunc;
  } else {
    mode |= std::ios::app;
  }

  std::ofstream out_file;
  out_file.open(path, mode);
  out_file << buff;
  out_file.close();

  return true;
}

bool ReadStrFromFile(CTStringView path, schar* buff,
                     [[maybe_unused]] usize buff_len, usize* out_len) {
  std::ifstream input_stream;
  input_stream.exceptions(std::ifstream::failbit | std::ifstream::badbit);
  auto is_open{false};
  COMET_ASSERT(buff != nullptr, "file_system::ReadStrFromFile",
               "buffer is null");
  COMET_ASSERT(buff_len > 0, "file_system::ReadStrFromFile",
               "buffer length is zero");

  try {
    input_stream.open(path, std::ios::in);
    is_open = input_stream.is_open();
  } catch (std::runtime_error& error) {
    COMET_LOG_ERROR(LoggerType::Core, "file_system::ReadStrFromFile",
                    "file open failed", "path", path, "reason", error.what());
    is_open = false;
  }

  if (!is_open) {
    buff[0] = '\0';
    return false;
  }

  // Get character count.
  input_stream.ignore(kSStreamSizeMax);
  const auto file_size{input_stream.gcount()};

  COMET_ASSERT(buff_len > static_cast<usize>(file_size),
               "file_system::ReadStrFromFile", "file is too large for buffer",
               "path", path, "file_size", file_size, "buffer_len", buff_len);

  input_stream.clear();  // Reset file (EOF flag is set).
  input_stream.seekg(0, std::ios_base::beg);
  input_stream.read(buff, file_size);
  buff[file_size] = '\0';
  input_stream.close();

  if (out_len != nullptr) {
    *out_len = input_stream.gcount();
  }

  return true;
}

bool GetLine(std::istream& stream, schar* buff, usize buff_len,
             usize* out_len) {
  COMET_ASSERT(buff != nullptr, "file_system::GetLine", "buffer is null");

  if (buff_len == 0) {
    return false;
  }

  schar c;
  usize i{0};
  const auto max_line_len{buff_len - 1};

  while (i < max_line_len && stream.good() && stream.get(c) && c != '\n') {
    buff[i++] = c;
  }

  buff[i] = '\0';

  if (out_len != nullptr) {
    *out_len = i - 1;
  }

  return i > 0 && i != buff_len;
}

bool CreateFile(CTStringView path, bool is_recursive) {
  if (path.IsEmpty()) {
    return false;
  }

  const auto last_character{path.GetLast()};

  if (IsSlash(last_character)) {
    return false;
  }

  const auto directory_path{GetParentPath(path)};

  if (is_recursive) {
    if (!CreateDirectory(directory_path, true)) {
      return false;
    }
  }

  if (!IsDirectory(directory_path) || !Exists(directory_path)) {
    return false;
  }

  return WriteStrToFile(path, "", true);
}

bool CreateDirectory(CTStringView path, bool is_recursive) {
#ifdef COMET_MSVC
  const auto is_created{MSVC_CREATE_DIRECTORY(path, nullptr) ||
                        GetLastError() == ERROR_ALREADY_EXISTS};

  if (!is_recursive || is_created) {
    return is_created;
  }

  return CreateDirectory(GetParentPath(path), true) &&
             MSVC_CREATE_DIRECTORY(path, nullptr) ||
         GetLastError() == ERROR_ALREADY_EXISTS;
#else
  if (mkdir(path, S_IRWXU | S_IRGRP | S_IXGRP | S_IXOTH) == 0 ||
      errno == EEXIST) {
    return true;
  }

  if (!is_recursive) {
    return false;
  }

  return CreateDirectory(GetParentPath(path), true) && CreateDirectory(path);
#endif  // COMET_MSVC
}

bool Move(CTStringView previous_name, CTStringView new_name) {
  if (!Exists(previous_name) ||
      (Exists(new_name) && previous_name != new_name)) {
    return false;
  }

#ifdef COMET_MSVC
  return MSVC_MOVE_FILE(previous_name, new_name) != 0;
#else
  return rename(previous_name, new_name) == 0;
#endif  // COMET_MSVC
}

bool Remove(CTStringView path, bool is_recursive) {
  if (IsFile(path)) {
#ifdef COMET_MSVC
    return MSVC_DELETE_FILE(path) != 0;
#else
    return unlink(path) == 0;
#endif  // COMET_MSVC
  }

  if (!is_recursive) {
#ifdef COMET_MSVC
    return MSVC_REMOVE_DIRECTORY(path);
#else
    return rmdir(path) == 0;
#endif  // COMET_MSVC
  }

#ifdef COMET_MSVC
  MSVC_WIN32_FIND_DATA find_data;
  // Keep the search pattern and each child path owned across recursion.
  const auto pattern{Append(path, COMET_TCHAR("*"))};
  const auto file_handle{MSVC_FIND_FIRST_FILE(pattern.GetCTStr(), &find_data)};

  if (file_handle == INVALID_HANDLE_VALUE) {
    return false;
  }

  do {
    const auto path_len{GetLength(find_data.cFileName)};

    if (AreStringsEqual(find_data.cFileName, path_len,
                        kDotFolderName.GetCTStr(),
                        kDotFolderName.GetLength()) ||
        AreStringsEqual(find_data.cFileName, path_len,
                        kDotDotFolderName.GetCTStr(),
                        kDotDotFolderName.GetLength())) {
      continue;
    }

    const auto sub_path{
        Append(path, CTStringView{find_data.cFileName, path_len})};

    if (find_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
      if (!Remove(sub_path, true)) {
        FindClose(file_handle);
        return false;
      }

      continue;
    }

    if (!MSVC_DELETE_FILE(sub_path.GetCTStr())) {
      FindClose(file_handle);
      return false;
    }
  } while (MSVC_FIND_NEXT_FILE(file_handle, &find_data) != 0);

  FindClose(file_handle);
  return MSVC_REMOVE_DIRECTORY(path);
#else
  auto* dir{opendir(path)};

  if (dir == nullptr) {
    return false;
  }

  struct dirent* entry{nullptr};
  tchar buff[kMaxPathLength]{COMET_TCHAR('\0')};

  while ((entry = readdir(dir)) != nullptr) {
    const auto dir_len{GetLength(entry->d_name)};

    if (entry->d_type == DT_DIR &&
        (AreStringsEqual(entry->d_name, dir_len, kDotFolderName.GetCTStr(),
                         kDotFolderName.GetLength()) ||
         AreStringsEqual(entry->d_name, dir_len, kDotDotFolderName.GetCTStr(),
                         2))) {
      continue;
    }

    const CTStringView folder_name{entry->d_name, dir_len};
    Append(path, folder_name, buff, kMaxPathLength);

    if (entry->d_type == DT_DIR) {
      if (!Remove(buff, true)) {
        closedir(dir);
        return false;
      }

      continue;
    }

    if (unlink(buff) != 0) {
      perror("unlink");
      closedir(dir);
      return false;
    }
  }

  closedir(dir);
  return rmdir(path) == 0;
#endif  // COMET_MSVC
}

TString GetCurrentDirectory() {
  tchar path_str[kMaxPathLength]{COMET_TCHAR('\0')};
  [[maybe_unused]] auto is_ok{false};

#ifdef COMET_MSVC
  is_ok = MSVC_GET_CURRENT_DIRECTORY(kMaxPathLength, path_str) != 0;
#else
  is_ok = getcwd(path_str, kMaxPathLength) != nullptr;
#endif  // COMET_MSVC

  COMET_ASSERT(is_ok, "file_system::GetCurrentDirectory",
               "could not get current directory");
  TString path{reinterpret_cast<const tchar*>(path_str)};
  Clean(path);
  return path;
}

TString GetDirectoryPath(CTStringView path) {
  const auto is_directory{IsDirectory(path)};
  const auto is_file{IsFile(path)};

  if (!is_directory && !is_file) {
    return TString{};
  }

  if (is_directory) {
    TString directory_path{path.GetCTStr()};
    return directory_path;
  }

  return GetParentPath(path);
}

TString GetName(CTStringView path) {
  if (path.IsEmpty()) {
    return TString{};
  }

  usize offset;
#ifdef COMET_WINDOWS
  TmpPathBuffer buffer{path.GetLength()};
  auto* normalized_path{buffer.GetData()};

  CopyWithNormalizedSlashes(path, normalized_path);
#else
  const auto* normalized_path{path.GetCTStr()};
#endif  // COMET_WINDOWS

  if (IsSlash(path.GetLast())) {
    offset = GetNthToLastIndexOf(normalized_path, path.GetLength(),
                                 COMET_TCHAR('/'), 1);
  } else {
    offset =
        GetLastIndexOf(normalized_path, path.GetLength(), COMET_TCHAR('/'));
  }

  if (offset == kInvalidIndex || offset == path.GetLength() - 1) {
    return TString{};
  }

  ++offset;
  return path.GenerateSubString(offset);
}

TString GetExtension(CTStringView path, bool is_force_lowercase) {
  auto offset{GetLastIndexOf(path, path.GetLength(), COMET_TCHAR('.'))};

  if (offset == kInvalidIndex || offset == path.GetLength() - 1) {
    return TString{};
  }

  ++offset;
  TString extension{};
  extension.Resize(path.GetLength() - offset);
  GetSubString(extension.GetTStr(), path, path.GetLength(), offset);

  if (is_force_lowercase) {
    for (usize i{0}; i < extension.GetLength(); ++i) {
      extension[i] = ToLower(extension[i]);
    }
  }

  return extension;
}

void ReplaceExtension(CTStringView extension, TString& path,
                      bool is_force_lowercase) {
  if (path.IsEmpty()) {
    return;
  }

  auto dot_pos{path.GetNthToLastIndexOf(COMET_TCHAR('.'), 1)};

  // Case: no extension. New extension will be appended at the end of the path.
  if (dot_pos == kInvalidIndex) {
    dot_pos = GetLength(path);
  }

  if (extension.IsEmpty()) {
    path.Resize(dot_pos);
    return;
  }

  const auto anchor{dot_pos + 1};
  path.Resize(anchor + extension.GetLength());

  if (is_force_lowercase) {
    for (usize i{0}; i < extension.GetLength(); ++i) {
      path[anchor + i] = ToLower(extension[i]);
    }
  } else {
    for (usize i{0}; i < extension.GetLength(); ++i) {
      path[anchor + i] = extension[i];
    }
  }
}

TString GetNormalizedPath(CTStringView path) {
  // Case: empty path. Returning empty path as well.
  if (path.IsEmpty()) {
    return TString{};
  }

  usize normalized_cursor{0};
  TmpPathBuffer buffer{path.GetLength()};
  auto* normalized{buffer.GetData()};
  const auto is_absolute{IsAbsolute(path)};
  auto is_previous_slash{false};
  auto dot_index{kInvalidIndex};
  auto dot_dot_index{kInvalidIndex};

  usize pre_i{0};
  usize start_anchor{0};

  // Case: path is absolute. Copy root and ignore every dot-dot folders that
  // follow immediately after.
  if (is_absolute) {
#ifdef COMET_WINDOWS
    // Copy letter and colon.
    normalized[normalized_cursor++] = path[pre_i++];
    normalized[normalized_cursor++] = path[pre_i++];
#endif  // COMET_WINDOWS
    // Ignore all leading slashes.
    while (IsSlash(path[pre_i]) && pre_i < path.GetLength()) {
      ++pre_i;
    }

    // Add only one leading slash.
    normalized[normalized_cursor++] = kNativeSlash;

    // Ignore all dot and dot-dot folder names and their related slashes.
    auto is_dot{false};
    auto is_dot_dot{false};
    auto is_non_dot_dot{false};
    start_anchor = pre_i - 1;

    while (!is_non_dot_dot && pre_i < path.GetLength()) {
      const auto c{path[pre_i++]};

      if (IsSlash(c)) {
        start_anchor = pre_i - 1;
        is_dot = false;
        is_dot_dot = false;
        continue;
      }

      if (c == kDotFolderName) {
        if (!is_dot) {
          is_dot = true;
          continue;
        }

        if (!is_dot_dot) {
          is_dot_dot = true;
          continue;
        }
      }

      is_non_dot_dot = true;

      // Add one because it contains the last slash index for now.
      ++start_anchor;
    }
    // Case: path is relative.
    // Copy all the dot-dot folder names and their related slashes. Ignore all
    // the dot ones.
  } else {
    auto is_dot{false};
    auto is_dot_dot{false};
    auto is_non_dot_dot{false};

    while (!is_non_dot_dot && pre_i < path.GetLength()) {
      const auto c{path[pre_i++]};

      if (IsSlash(c)) {
        // Case: we had a dot-dot folder previously.
        if (is_dot_dot) {
          Copy(normalized, kDotDotFolderName.GetCTStr(),
               kDotDotFolderName.GetLength(), normalized_cursor);
          normalized_cursor += kDotDotFolderName.GetLength();

          const auto current_dot_dot_index = kDotDotFolderName.GetLength() - 1;

          if (normalized_cursor > current_dot_dot_index &&
              !IsSlash(normalized[normalized_cursor - current_dot_dot_index])) {
            normalized[normalized_cursor++] = kNativeSlash;
          }
        }

        start_anchor = pre_i - 1;
        is_dot = false;
        is_dot_dot = false;
        continue;
      }

      if (c == kDotFolderName) {
        if (!is_dot) {
          is_dot = true;
          continue;
        }

        if (!is_dot_dot) {
          is_dot_dot = true;
          continue;
        }
      }

      is_non_dot_dot = true;
    }

    if (is_dot_dot) {
      Copy(normalized, kDotDotFolderName.GetCTStr(),
           kDotDotFolderName.GetLength(), normalized_cursor);
      normalized_cursor += kDotDotFolderName.GetLength();
      start_anchor = path.GetLength();
    }
  }

  is_previous_slash =
      normalized_cursor != 0 && IsSlash(normalized[normalized_cursor - 1]);

  for (usize i{start_anchor}; i < path.GetLength(); ++i) {
    const auto c{path[i]};

    if (IsSlash(c)) {
      if (is_previous_slash) {
        // Ignore duplicated slashes.
        continue;
      }

      if (dot_dot_index != kInvalidIndex) {
        // Case: non-dot-dot filename + directory separator + dot-dot folder
        // name.
        //
        // Remove last filename added as the dot-dot folder name cancels it out.
        normalized_cursor -=
            kDotDotFolderName
                .GetLength();  // Set cursor to last slash and remove it.

        while (!IsSlash(normalized[normalized_cursor]) &&
               normalized_cursor != 0) {
          --normalized_cursor;
        }

        dot_index = kInvalidIndex;
        dot_dot_index = kInvalidIndex;
        continue;
      } else if (dot_index != kInvalidIndex) {
        // Case: dot folder name. Ignoring it.
        dot_index = kInvalidIndex;
        continue;
      }

      // Case: slash. Normalizing it.
      normalized[normalized_cursor++] = kNativeSlash;
      is_previous_slash = true;
      continue;
    }

    is_previous_slash = false;

    if (c == kDotFolderName) {
      if (dot_index != kInvalidIndex) {
        dot_dot_index = normalized_cursor;
        continue;
      }

      dot_index = normalized_cursor;
      continue;
    }

    while (dot_index != kInvalidIndex && dot_index != i) {
      normalized[normalized_cursor++] = path[dot_index++];
    }

    normalized[normalized_cursor++] = path[i];
    dot_index = kInvalidIndex;
    dot_dot_index = kInvalidIndex;
  }

  if (dot_dot_index != kInvalidIndex) {
    normalized_cursor -=
        kDotDotFolderName
            .GetLength();  // Set cursor to last slash and remove it.

    while (!IsSlash(normalized[normalized_cursor]) && normalized_cursor != 0) {
      --normalized_cursor;
    }

    if (normalized_cursor > 0) {
      ++normalized_cursor;
    }
  } else if (dot_index != kInvalidIndex && normalized_cursor != 0 &&
             !IsSlash(normalized[normalized_cursor - 1])) {
    ++normalized_cursor;
  }

  if (normalized_cursor == 0) {
    normalized[normalized_cursor++] = COMET_TCHAR('.');
  }

  normalized[normalized_cursor] = COMET_TCHAR('\0');
  return TString{normalized, GetLength(normalized)};
}

TString GetAbsolutePath(CTStringView relative_path) {
  tchar path_str[kMaxPathLength]{COMET_TCHAR('\0')};
  auto is_ok{false};

#ifdef COMET_MSVC
  is_ok = MSVC_GET_FULL_PATH_NAME(relative_path.GetCTStr(), kMaxPathLength,
                                  path_str, nullptr) != 0;
#else
  is_ok = realpath(relative_path.GetCTStr(), path_str) != nullptr;

  if (!is_ok) {
    auto last_slash{GetLastIndexOf(relative_path.GetCTStr(),
                                   relative_path.GetLength(), kNativeSlash)};
    auto len{last_slash + 1};

    if (last_slash != kInvalidIndex) {
      TmpPathBuffer buffer{len};
      auto* tmp{buffer.GetData()};
      Copy(tmp, relative_path, len);
      tmp[len] = COMET_TCHAR('\0');

      while (!is_ok && last_slash != kInvalidIndex) {
        is_ok = realpath(tmp, path_str) != nullptr;

        if (!is_ok) {
          last_slash = GetLastIndexOf(tmp, len, kNativeSlash);

          if (last_slash != kInvalidIndex) {
            len = last_slash + 1;
          }

          tmp[len] = COMET_TCHAR('\0');
        }
      }
    }

    if (is_ok) {
      const usize abs_len{GetLength(path_str)};

      if (abs_len > 0 && path_str[abs_len - 1] != kNativeSlash) {
        path_str[abs_len] = kNativeSlash;
        path_str[abs_len + 1] = COMET_TCHAR('\0');
      }

      Append(path_str, relative_path.GetCTStr() + len, path_str,
             kMaxPathLength);
    }
  }

#endif  // COMET_MSVC

  COMET_ASSERT(is_ok, "file_system::GetAbsolutePath",
               "could not get absolute path", "path", relative_path);
  auto path{TString{reinterpret_cast<const tchar*>(path_str)}};
  Clean(path);
  return path;
}

TString GetCanonicalPath(CTStringView path, bool allow_missing) {
  namespace fs = std::filesystem;

  if (path.IsEmpty()) {
    return {};
  }

  std::error_code error;
  const auto absolute{fs::absolute(fs::path{path.GetCTStr()}, error)};

  if (error) {
    return {};
  }

  const auto canonical{allow_missing ? fs::weakly_canonical(absolute, error)
                                     : fs::canonical(absolute, error)};

  if (error) {
    return {};
  }

  const auto& native{canonical.native()};
  return TString{native.c_str(), native.size()};
}

bool IsPathWithin(CTStringView path, CTStringView root) {
  if (path.IsEmpty() || root.IsEmpty()) {
    return false;
  }

  const std::filesystem::path child{path.GetCTStr()};
  const std::filesystem::path parent{root.GetCTStr()};
  auto child_it{child.begin()};

  for (const auto& component : parent) {
    if (component.empty()) {
      continue;
    }

    if (child_it == child.end()) {
      return false;
    }

#ifdef COMET_WINDOWS
    const auto& candidate{child_it->native()};
    const auto& expected{component.native()};

    const auto both_separators{candidate.size() == 1 && expected.size() == 1 &&
                               IsSlash(candidate[0]) && IsSlash(expected[0])};

    if (!both_separators &&
        CompareStringOrdinal(
            candidate.c_str(), static_cast<int>(candidate.size()),
            expected.c_str(), static_cast<int>(expected.size()),
            TRUE) != CSTR_EQUAL) {
      return false;
    }
#else
    if (*child_it != component) {
      return false;
    }
#endif  // COMET_WINDOWS

    ++child_it;
  }

  return true;
}

TString GetPathFromUtf8(const schar* path) {
  if (path == nullptr || *path == '\0') {
    return {};
  }

#ifdef COMET_WIDE_TCHAR
  const auto size{
      MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, nullptr, 0)};

  if (size <= 0) {
    return {};
  }

  TString native{};
  native.Resize(static_cast<usize>(size - 1));

  if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1,
                          native.GetTStr(), size) != size) {
    return {};
  }

  return native;
#else
  return TString{path};
#endif  // COMET_WIDE_TCHAR
}

NarrowPathBuffer::NarrowPathBuffer(CTStringView path) {
#ifdef COMET_WIDE_TCHAR
  const auto code_page{GetACP()};
  const auto is_utf8{code_page == CP_UTF8};
  const auto flags{is_utf8 ? WC_ERR_INVALID_CHARS : WC_NO_BEST_FIT_CHARS};
  BOOL used_default{FALSE};
  auto* used_default_ptr{is_utf8 ? nullptr : &used_default};
  const auto size{WideCharToMultiByte(code_page, flags, path.GetCTStr(), -1,
                                      nullptr, 0, nullptr, used_default_ptr)};

  if (size <= 0 || used_default != FALSE) {
    return;
  }

  auto* buffer{inline_data_};

  if (static_cast<usize>(size) > kInlineCapacity) {
    overflow_ = Array<schar>{&memory::GetScratchAllocator()};
    overflow_.Resize(static_cast<usize>(size));
    buffer = overflow_.GetData();
  }

  if (WideCharToMultiByte(code_page, flags, path.GetCTStr(), -1, buffer, size,
                          nullptr, used_default_ptr) == size &&
      used_default == FALSE) {
    data_ = buffer;
  }
#else
  data_ = path.GetCTStr();
#endif  // COMET_WIDE_TCHAR
}

TString GetRelativePath(CTStringView to, CTStringView from) {
  const auto* from_p{from.GetCTStr()};
  const auto* to_p{to.GetCTStr()};
  const tchar* from_cursor;
  const tchar* to_cursor;

#ifdef COMET_WINDOWS
  const auto from_root_type{GetRootType(from)};
  const auto to_root_type{GetRootType(to)};

  if (from_root_type != to_root_type || from_root_type == RootType::Unknown) {
    return TString{};
  }

  switch (from_root_type) {
    case RootType::Unix:
      from_cursor = from_p + 1;
      to_cursor = to_p + 1;
      break;
    case RootType::WindowsDriveLetter:
      // Case: drive letters won't match. No relative path possible.
      if (from[0] != to[0]) {
        return TString{};
      }

      from_cursor = from_p + 3;
      to_cursor = to_p + 3;
      break;
    case RootType::WindowsExtended:
      from_cursor = from_p + 4;
      to_cursor = to_p + 4;
      break;
    case RootType::WindowsUnc:
      from_cursor = from_p + 8;
      to_cursor = to_p + 8;
      break;
    // Path is relative. We don't have anything to do.
    case RootType::Invalid:
      from_cursor = from_p;
      to_cursor = to_p;
      break;
    default:
      COMET_ASSERT(false, "file_system::GetRelativePath",
                   "root type is invalid", "root_type",
                   GetRootTypeLabel(from_root_type), "root_type_value",
                   ToUnderlying(from_root_type));
      from_cursor = from_p;
      to_cursor = to_p;
  }
#else
  const auto is_from_absolute{IsAbsolute(from)};
  const auto is_to_absolute{IsAbsolute(to)};

  if (is_from_absolute != is_to_absolute) {
    return TString{};
  }

  if (is_from_absolute) {
    from_cursor = from_p + 1;
    to_cursor = to_p + 1;
  } else {
    from_cursor = from_p;
    to_cursor = to_p;
  }
#endif  // COMET_WINDOWS

  const auto* from_end{from_p + from.GetLength()};
  const auto* to_end{to_p + to.GetLength()};

  // 1. 1st non-matching element with from & to (process every . and .. along
  // the way).
  const tchar* from_folder_cursor{nullptr};
  const tchar* to_folder_cursor{nullptr};

  while (from_cursor < from_end && to_cursor < to_end) {
    from_folder_cursor = GetNextElementForRelativePath(from_cursor, from_end);
    to_folder_cursor = GetNextElementForRelativePath(to_cursor, to_end);
    auto are_equal{true};
    auto is_from_slash{IsSlash(*from_folder_cursor)};
    auto is_to_slash{IsSlash(*to_folder_cursor)};

    while (!is_from_slash && !is_to_slash && from_folder_cursor < from_end &&
           to_folder_cursor < to_end) {
      if (*from_folder_cursor != *to_folder_cursor) {
        are_equal = false;
        break;
      }

      ++from_folder_cursor;
      ++to_folder_cursor;
      is_from_slash = IsSlash(*from_folder_cursor);
      is_to_slash = IsSlash(*to_folder_cursor);
    }

    from_cursor = is_from_slash ? from_folder_cursor + 1 : from_folder_cursor;
    to_cursor = is_to_slash ? to_folder_cursor + 1 : to_folder_cursor;

    if (!are_equal) {
      break;
    }
  }

  const auto relative_path_len{from_end - from_cursor + to_end - to_cursor};

  if (relative_path_len == 0) {
    return TString{kDotFolderName.GetCTStr(), kDotFolderName.GetLength()};
  }

  // 2. Get tmp string with specific size to contain both remaining paths.
  TmpPathBuffer buffer{static_cast<usize>(relative_path_len)};
  auto* relative_path{buffer.GetData()};
  usize relative_path_cursor{0};
  auto is_previous_slash{IsSlash(*from_cursor)};

  // 3. Add dot-dot folders  for every folder remaining in from. If a dot-dot
  // folder is found, cancel the last one added.
  auto is_dot{false};
  auto is_dot_dot{false};
  auto is_non_dot_dot{false};

  while (from_cursor < from_end) {
    if (IsSlash(*from_cursor++)) {
      is_non_dot_dot = false;

      if (is_dot_dot) {
        is_dot = false;
        is_dot_dot = false;

        // Case: nothing has been copied yet.
        if (relative_path_cursor == 0) {
          Copy(relative_path, kDotDotFolderName.GetCTStr(),
               kDotDotFolderName.GetLength(), relative_path_cursor);
          relative_path_cursor += kDotDotFolderName.GetLength();
          relative_path[relative_path_cursor++] = kNativeSlash;
        }

        relative_path_cursor -= kDotDotFolderName.GetLength() + 1;
        is_previous_slash = false;
        continue;
      }

      if (is_dot) {
        is_dot = false;
        is_previous_slash = false;
        continue;
      }

      if (!is_previous_slash) {
        if (relative_path_cursor > 0) {
          relative_path[relative_path_cursor++] = kNativeSlash;
        }

        Copy(relative_path, kDotDotFolderName.GetCTStr(),
             kDotDotFolderName.GetLength(), relative_path_cursor);
        relative_path_cursor += kDotDotFolderName.GetLength();
        is_previous_slash = true;
      }

      continue;
    }

    is_previous_slash = false;
    is_non_dot_dot = true;
  }

  if (is_non_dot_dot) {
    if (relative_path_cursor > 0) {
      relative_path[relative_path_cursor++] = kNativeSlash;
    }

    Copy(relative_path, kDotDotFolderName.GetCTStr(),
         kDotDotFolderName.GetLength(), relative_path_cursor);
    relative_path_cursor += kDotDotFolderName.GetLength();
  }

  const auto to_copy_len{static_cast<usize>(to_end - to_cursor)};

  if (relative_path_cursor == 0 && to_copy_len == 0) {
    return TString{kDotFolderName.GetCTStr(), kDotFolderName.GetLength()};
  }

  if (relative_path_cursor > 0 &&
      !IsSlash(relative_path[relative_path_cursor - 1]) && to_copy_len > 0 &&
      !IsSlash(*to_cursor)) {
    relative_path[relative_path_cursor++] = kNativeSlash;
  }

  // 4. Add the rest for every folder in to.
  Copy(relative_path, to_cursor, to_copy_len, relative_path_cursor);

  relative_path_cursor += to_copy_len;
  relative_path[relative_path_cursor++] = COMET_TCHAR('\0');

  // 5. Return normalized version.
  return GetNormalizedPath(relative_path);
}

TString GetRelativePath(CTStringView absolute_path) {
  return GetRelativePath(absolute_path, GetCurrentDirectory());
}

TString GetParentPath(CTStringView current_path) {
  if (current_path.IsEmpty()) {
    return TString{};
  }

  auto cursor{current_path.GetLength() - 1};

  if (cursor > 0 && IsSlash(current_path[cursor])) {
    --cursor;
  }

  while (cursor > 0 && !IsSlash(current_path[cursor])) {
    --cursor;
  }

  if (cursor == 0) {
    TString parent_path{kNativeSlash};
    return parent_path;
  }

  TString parent_path{current_path.GetCTStr(),
                      current_path.GetCTStr() + cursor};
  Clean(parent_path);
  return parent_path;
}

bool IsDirectory(CTStringView path) {
  if (path.IsEmpty()) {
    return false;
  }

#ifdef COMET_MSVC
  const auto attributes{MSVC_GET_FILE_ATTRIBUTES(path)};
  return attributes != 0xFFFFFFFF && attributes & FILE_ATTRIBUTE_DIRECTORY;
#else
  struct stat status;
  return stat(path, &status) != -1 && S_ISDIR(status.st_mode);
#endif  // COMET_MSVC
}

bool IsFile(CTStringView path) {
  if (path.IsEmpty()) {
    return false;
  }

#ifdef COMET_MSVC
  const auto attributes{MSVC_GET_FILE_ATTRIBUTES(path)};
  return attributes != 0xFFFFFFFF &&
         (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
#else
  struct stat status;
  return stat(path, &status) != -1 && S_ISREG(status.st_mode);
#endif  // COMET_MSVC
}

RootType GetRootType(CTStringView path) {
  if (path.IsEmpty()) {
    return RootType::Invalid;
  }

#ifdef COMET_MSVC
  // Check for root paths.
  if (IsSlash(path[0])) {
    return RootType::Unix;
  }

  // Check for drive letters.
  if (path.GetLength() >= 3 && IsAlpha(path[0]) && path[1] == ':' &&
      IsSlash(path[2])) {
    return RootType::WindowsDriveLetter;
  }

  // Check for extended paths.
  if (path.GetLength() >= 4) {
    tchar tmp[5];
    Copy(tmp, path, 4);
    tmp[4] = COMET_TCHAR('\0');

    if (AreStringsEqual(tmp, 4, COMET_TCHAR("\\\\?\\"), 4)) {
      return RootType::WindowsExtended;
    }
  }

  // Check for UNC paths.
  if (path.GetLength() >= 8) {
    tchar tmp[9];
    Copy(tmp, path, 8);
    tmp[8] = COMET_TCHAR('\0');

    if (AreStringsEqual(tmp, 8, COMET_TCHAR("\\\\?\\UNC\\"), 8)) {
      return RootType::WindowsUnc;
    }
  }

  return RootType::Invalid;
#else
  return IsSlash(path[0]) ? RootType::Unix : RootType::Invalid;
#endif  // COMET_MSVC
}

bool IsAbsolute(CTStringView path) {
  const auto root_type{GetRootType(path)};
  return root_type != RootType::Unknown && root_type != RootType::Invalid;
}

bool IsRelative(CTStringView path) {
  if (path.IsEmpty()) {
    return false;
  }

  return !IsAbsolute(path);
}

bool Exists(CTStringView path) {
#ifdef COMET_MSVC
  struct _stat64i32 status;
  return _wstat(path.GetCTStr(), &status) == 0;
#else
  struct stat status;
  return stat(path.GetCTStr(), &status) == 0;
#endif  // COMET_MSVC
}

bool IsPathEmpty(CTStringView path) {
  COMET_ASSERT(Exists(path), "file_system::IsPathEmpty", "path does not exist",
               "path", path);

  if (IsFile(path)) {
    return GetSize(path) == 0;
  }

#ifdef COMET_MSVC
  MSVC_WIN32_FIND_DATA find_data;
  // Add 1 character for *, 1 for an extra-slash (which could be needed) and 1
  // for the null terminator.
  const auto full_path_capacity{path.GetLength() + 3};
  TmpPathBuffer buffer{full_path_capacity - 1};
  auto* full_path{buffer.GetData()};
  usize full_path_len{0};
  Append(path, COMET_TCHAR("*"), full_path, full_path_capacity, &full_path_len);
  const auto file_handle{MSVC_FIND_FIRST_FILE(full_path, &find_data)};

  if (file_handle == INVALID_HANDLE_VALUE) {
    return true;
  }

  do {
    const auto path_len{GetLength(find_data.cFileName)};

    if (AreStringsEqual(find_data.cFileName, path_len,
                        kDotFolderName.GetCTStr(),
                        kDotFolderName.GetLength()) ||
        AreStringsEqual(find_data.cFileName, path_len,
                        kDotDotFolderName.GetCTStr(),
                        kDotDotFolderName.GetLength())) {
      continue;
    }

    FindClose(file_handle);
    return false;
  } while (MSVC_FIND_NEXT_FILE(file_handle, &find_data) != 0);

  FindClose(file_handle);
  return true;
#else
  struct stat status;

  if (stat(path.GetCTStr(), &status) != 0) {
    return false;
  }

  COMET_ASSERT(S_ISDIR(status.st_mode), "file_system::IsPathEmpty",
               "path is not a directory", "path", path);

  auto* dir{opendir(path)};

  COMET_ASSERT(dir != nullptr, "file_system::IsPathEmpty",
               "directory open failed", "path", path);

  struct dirent* entry{nullptr};

  while ((entry = readdir(dir))) {
    const auto dir_len{GetLength(entry->d_name)};

    if (entry->d_type == DT_DIR &&
        (AreStringsEqual(entry->d_name, dir_len, kDotFolderName.GetCTStr(),
                         kDotFolderName.GetLength()) ||
         AreStringsEqual(entry->d_name, dir_len, kDotDotFolderName.GetCTStr(),
                         2))) {
      continue;
    }

    if (entry->d_type == DT_REG || entry->d_type == DT_DIR) {
      closedir(dir);
      return false;
    }
  }

  closedir(dir);
  return true;
#endif  // COMET_MSVC
}

void AppendTo(CTStringView to_append, tchar* buff,
              [[maybe_unused]] usize buff_len, usize* out_len) {
  COMET_ASSERT(buff != nullptr, "file_system::AppendTo", "buffer is null");
  COMET_ASSERT(buff_len > 0, "file_system::AppendTo", "buffer length is zero");

  const usize current_len{GetLength(buff)};

  if (to_append.IsEmpty()) {
    if (out_len != nullptr) {
      *out_len = current_len;
    }
    return;
  }

  usize buff_offset{current_len};

  if (buff_offset > 0) {
    if (!IsSlash(buff[buff_offset - 1]) && !IsSlash(to_append[0])) {
      buff[buff_offset++] = kNativeSlash;
    } else if (IsSlash(buff[buff_offset - 1]) && IsSlash(to_append[0])) {
      --buff_offset;
    }
  }

  const usize new_len{buff_offset + to_append.GetLength()};
  COMET_ASSERT(buff_len > new_len, "file_system::AppendTo",
               "buffer is too small", "buffer_len", buff_len, "required_len",
               new_len + 1);

  Copy(buff, to_append, to_append.GetLength(), buff_offset);
  buff[new_len] = COMET_TCHAR('\0');

  if (out_len != nullptr) {
    *out_len = new_len;
  }
}

void Append(CTStringView path_a, CTStringView path_b, tchar* buff,
            usize buff_len, usize* out_len) {
  COMET_ASSERT(buff != nullptr, "file_system::Append", "buffer is null");
  const auto path_a_len{path_a.GetLength()};
  COMET_ASSERT(buff_len >= path_a_len, "file_system::Append",
               "buffer is too small", "buffer_len", buff_len, "path_a_len",
               path_a_len);

  Copy(buff, path_a, path_a_len);
  buff[path_a_len] = COMET_TCHAR('\0');
  AppendTo(path_b, buff, buff_len, out_len);
}

TString Append(CTStringView path_a, CTStringView path_b) {
  TString path{};
  // Worst case: path_a and path_b don't contain a trailing/forwarding
  // (respectively) slash, so we need to add 1 character to store it.
  path.Reserve(path_a.GetLength() + path_b.GetLength() + 1);
  path = path_a;
  usize path_len;
  AppendTo(path_b, path.GetTStr(), path.GetCapacity() + 1, &path_len);
  path.Resize(path_len);
  return path;
}

void RemoveTrailingSlashes(TString& str) {
  if (str.IsEmpty()) {
    return;
  }

  usize i{str.GetLength() - 1};

  while (IsSlash(str[i]) && i != kInvalidIndex) {
    --i;
  }

  if (i >= str.GetLength() - 1) {
    return;
  }

  str.Resize(i + 1);
}

f64 GetLastModificationTime(CTStringView path) {
  if (!Exists(path)) {
    return -1;
  }

#ifdef COMET_MSVC
  struct _stat64i32 status;

  if (_wstat(path.GetCTStr(), &status) == 0) {
    return static_cast<f64>(status.st_mtime);
  }
#else
  struct stat status;

  if (stat(path.GetCTStr(), &status) == 0) {
    return static_cast<f64>(status.st_mtime);
  }
#endif  // COMET_MSVC

  return -1.0;
}

void GetChecksum(CTStringView path, schar* checksum, usize checksum_len) {
  COMET_ASSERT(checksum_len > kSha256DigestSize, "file_system::GetChecksum",
               "checksum buffer is too small", "checksum_len", checksum_len,
               "required_len", kSha256DigestSize + 1);

  if (!IsFile(path)) {
    checksum[0] = '\0';
    return;
  }

  auto file{std::ifstream(path, std::ios::binary)};
  HashSha256(file, checksum, checksum_len);
  checksum[kSha256DigestSize] = COMET_TCHAR('\0');
}

bool ForEachDirectoryEntryRecursively(CTStringView root,
                                      DirectoryEntryFlags flags,
                                      DirectoryEntryCallback callback,
                                      void* context) {
  COMET_ASSERT(callback != nullptr,
               "file_system::ForEachDirectoryEntryRecursively",
               "callback is null");
  return DirectoryWalker{root, flags, callback, context}.Scan();
}

void NormalizeSlashes(tchar* str, usize len) {
  for (usize i{0}; i < len; ++i) {
    if (str[i] == COMET_TCHAR('\\')) {
      str[i] = COMET_TCHAR('/');
    }
  }
}

void NormalizeSlashes(tchar* str) {
  return NormalizeSlashes(str, GetLength(str));
}

void NormalizeSlashes(TString& str) {
  return NormalizeSlashes(str.GetTStr(), str.GetLength());
}

void MakeNative([[maybe_unused]] tchar* str, [[maybe_unused]] usize len) {
#ifdef COMET_MSVC
  for (usize i{0}; i < len; ++i) {
    if (str[i] == COMET_TCHAR('/')) {
      str[i] = COMET_TCHAR('\\');
    }
  }
#else
  return;
#endif  // COMET_MSVC
}

void MakeNative(tchar* str) { return MakeNative(str, GetLength(str)); }

void MakeNative(TString& str) {
  return MakeNative(str.GetTStr(), str.GetLength());
}

void Clean(tchar* str, usize len) {
#ifdef COMET_NORMALIZE_PATHS
  NormalizeSlashes(str, len);
#else
  MakeNative(str, len);
#endif  // COMET_NORMALIZE_PATHS
}

void Clean(tchar* str) { return Clean(str, GetLength(str)); }

void Clean(TString& str) { return Clean(str.GetTStr(), str.GetLength()); }

usize GetSize(CTStringView path) {
#ifdef COMET_MSVC
  WIN32_FILE_ATTRIBUTE_DATA status{};

  if (MSVC_GET_FILE_ATTRIBUTES_EX(path.GetCTStr(), GetFileExInfoStandard,
                                  &status)) {
    ULARGE_INTEGER size{};
    size.LowPart = status.nFileSizeLow;
    size.HighPart = status.nFileSizeHigh;
    return static_cast<usize>(size.QuadPart);
  }

  return 0;
#else
  struct stat status;

  if (stat(path.GetCTStr(), &status) == 0) {
    return static_cast<usize>(status.st_size);
  }

  return 0;
#endif  // COMET_MSVC
}
}  // namespace comet
