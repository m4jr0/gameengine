// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

// Precompiled. ////////////////////////////////////////////////////////////////
#include "tests_pch.h"
////////////////////////////////////////////////////////////////////////////////

// Tested. /////////////////////////////////////////////////////////////////////
#include "comet/core/file_system/file_system.h"
////////////////////////////////////////////////////////////////////////////////

// External. ///////////////////////////////////////////////////////////////////
#include <filesystem>
#include <string>

#include "catch2/catch_test_macros.hpp"
#include "catch2/reporters/catch_reporter_event_listener.hpp"
#include "catch2/reporters/catch_reporter_registrars.hpp"
////////////////////////////////////////////////////////////////////////////////

#include "comet/core/memory/allocator/scratch_allocator.h"
#include "comet/core/memory/allocator/system_allocator.h"
#include "comet/core/string/c_string.h"
#include "comet/core/container/array.h"
#include "comet/core/string/tmp_tchar_buffer.h"
#include "comet/core/string/tstring.h"

#ifndef COMET_NORMALIZE_PATHS
#define COMET_NORMALIZE_PATHS
#endif  // !COMET_NORMALIZE_PATHS

namespace comet {
namespace comettests {
const auto* test_dir{COMET_TCHAR("comettests_tests_file_system")};
comet::TString current_dir{};
comet::TString tmp_dir{};

class TestsFileSystemEventListener : public Catch::EventListenerBase {
  using Catch::EventListenerBase::EventListenerBase;

 public:
  void testRunStarting(Catch::TestRunInfo const&) override {
    current_dir = comet::GetCurrentDirectory();
    tmp_dir = comet::comettests::current_dir / comet::comettests::test_dir;
    comet::Remove(comet::comettests::tmp_dir, true);
  }

  void testRunEnded(Catch::TestRunStats const&) override {
    current_dir.Release();
    tmp_dir.Release();
  }
};

CATCH_REGISTER_LISTENER(TestsFileSystemEventListener)

TString FormatAbsolutePath(CTStringView absolute_path, tchar to_search,
                           const usize count) {
  if (absolute_path.IsEmpty() || count == 0) {
    return TString{absolute_path.GetCTStr()};
  }

  usize index_to_cut{GetNthToLastIndexOf(
      absolute_path.GetCTStr(), absolute_path.GetLength(), to_search, count)};

  if (index_to_cut == kInvalidIndex) {
    return TString{};
  }

  return TString{
      absolute_path.GenerateSubString(index_to_cut, absolute_path.GetLength())};
}
}  // namespace comettests
}  // namespace comet

TEST_CASE("File system management", "[comet::filesystem]") {
  SECTION("Create operations.") {
    REQUIRE(!comet::CreateFile(
        comet::Append(comet::comettests::tmp_dir, COMET_TCHAR("/test"))));

    REQUIRE(comet::CreateFile(
        comet::Append(comet::comettests::tmp_dir, COMET_TCHAR("/test")), true));

    comet::schar checksum[comet::kSha256DigestSize + 1];
    comet::GetChecksum(
        comet::Append(comet::comettests::tmp_dir, COMET_TCHAR("/test")),
        checksum, sizeof(checksum));

    REQUIRE(!comet::CreateFile(
        comet::Append(comet::comettests::tmp_dir, COMET_TCHAR("/test2/"))));

    REQUIRE(comet::CreateDirectory(
        comet::Append(comet::comettests::tmp_dir, COMET_TCHAR("/test3"))));

    REQUIRE(comet::CreateDirectory(
        comet::Append(comet::comettests::tmp_dir, COMET_TCHAR("/test4/"))));

    REQUIRE(!comet::CreateDirectory(comet::Append(
        comet::comettests::tmp_dir, COMET_TCHAR("/test5/test6"))));

    REQUIRE(comet::CreateDirectory(
        comet::Append(comet::comettests::tmp_dir, COMET_TCHAR("/test5/test6")),
        true));
  }

  SECTION("Read & write operations.") {
    constexpr auto* test_write{"test_write"};
    constexpr auto test_write_len{comet::GetLength(test_write)};

    // The file does not exist (yet).
    REQUIRE(comet::WriteStrToFile(
        comet::Append(comet::comettests::tmp_dir, COMET_TCHAR("/test7")),
        test_write));

    // The file already exists.
    REQUIRE(comet::WriteStrToFile(
        comet::Append(comet::comettests::tmp_dir, COMET_TCHAR("/test")),
        test_write));

    comet::schar test_read[4096];
    comet::usize test_read_len{0};

    REQUIRE(comet::ReadStrFromFile(
        comet::Append(comet::comettests::tmp_dir, COMET_TCHAR("/test7")),
        test_read, 4096, &test_read_len));

    REQUIRE(comet::AreStringsEqual(test_read, test_read_len, test_write,
                                   test_write_len));
  }

  SECTION("Move operations.") {
    // Checking with something that does not exist.
    REQUIRE(!comet::Move(
        comet::Append(comet::comettests::tmp_dir, COMET_TCHAR("/DOESNOTEXIST")),
        comet::Append(comet::comettests::tmp_dir, COMET_TCHAR("/test8"))));

    // Checking with a file.
    REQUIRE(comet::Move(
        comet::Append(comet::comettests::tmp_dir, COMET_TCHAR("/test7")),
        comet::Append(comet::comettests::tmp_dir, COMET_TCHAR("/test8"))));

    // Checking with a file on itself.
    REQUIRE(comet::Move(
        comet::Append(comet::comettests::tmp_dir, COMET_TCHAR("/test8")),
        comet::Append(comet::comettests::tmp_dir, COMET_TCHAR("/test8"))));

    // Checking with a folder.
    REQUIRE(comet::Move(
        comet::Append(comet::comettests::tmp_dir, COMET_TCHAR("/test4")),
        comet::Append(comet::comettests::tmp_dir, COMET_TCHAR("/test9"))));

    // Checking with a folder on itself.
    REQUIRE(comet::Move(
        comet::Append(comet::comettests::tmp_dir, COMET_TCHAR("/test9")),
        comet::Append(comet::comettests::tmp_dir, COMET_TCHAR("/test9"))));

    // Checking with a folder on a file.
    REQUIRE(!comet::Move(
        comet::Append(comet::comettests::tmp_dir, COMET_TCHAR("/test9")),
        comet::Append(comet::comettests::tmp_dir, COMET_TCHAR("/test8"))));

    // Checking with a file on a folder.
    REQUIRE(!comet::Move(
        comet::Append(comet::comettests::tmp_dir, COMET_TCHAR("/test8")),
        comet::Append(comet::comettests::tmp_dir, COMET_TCHAR("/test9"))));
  }

  SECTION("Files and folders operations.") {
    comet::StaticArray<const comet::TString, 3> dir_to_test{
        comet::comettests::tmp_dir / COMET_TCHAR("/test3"),
        comet::comettests::tmp_dir / COMET_TCHAR("/test5"),
        comet::comettests::tmp_dir / COMET_TCHAR("/test9")};
    comet::usize count{0};

    comet::ForEachDirectory(comet::comettests::tmp_dir,
                            [&](comet::CTStringView directory_path) {
                              for (const auto& path : dir_to_test) {
                                if (path == directory_path) {
                                  ++count;
                                  break;
                                }
                              }
                            });

    REQUIRE(count == dir_to_test.GetSize());

    comet::StaticArray<const comet::TString, 2> files_to_test{
        comet::comettests::tmp_dir / COMET_TCHAR("/test"),
        comet::comettests::tmp_dir / COMET_TCHAR("/test8")};
    count = 0;

    comet::ForEachFile(comet::comettests::tmp_dir,
                       [&](comet::CTStringView file_path) {
                         for (const auto& path : files_to_test) {
                           if (path == file_path) {
                             ++count;
                             break;
                           }
                         }
                       });

    REQUIRE(count == files_to_test.GetSize());

    comet::StaticArray<const comet::TString, 5> all_test{
        comet::comettests::tmp_dir / COMET_TCHAR("/test"),
        comet::comettests::tmp_dir / COMET_TCHAR("/test3"),
        comet::comettests::tmp_dir / COMET_TCHAR("/test5"),
        comet::comettests::tmp_dir / COMET_TCHAR("/test8"),
        comet::comettests::tmp_dir / COMET_TCHAR("/test9")};
    count = 0;

    comet::ForEachFileAndDirectory(comet::comettests::tmp_dir,
                                   [&](comet::CTStringView other_path) {
                                     for (const auto& path : all_test) {
                                       if (path == other_path) {
                                         ++count;
                                         break;
                                       }
                                     }
                                   });

    REQUIRE(count == all_test.GetSize());

    comet::StaticArray<const comet::TString, 1> does_not_exist{
        comet::comettests::tmp_dir / COMET_TCHAR("/DOESNOTEXIST")};
    count = 0;

    comet::ForEachDirectory(comet::comettests::tmp_dir,
                            [&](comet::CTStringView directory_path) {
                              for (const auto& path : does_not_exist) {
                                if (path == directory_path) {
                                  ++count;
                                  break;
                                }
                              }
                            });

    REQUIRE(count == 0);
    count = 0;

    comet::ForEachFile(comet::comettests::tmp_dir,
                       [&](comet::CTStringView file_path) {
                         for (const auto& path : all_test) {
                           if (path == file_path) {
                             ++count;
                             break;
                           }
                         }
                       });

    REQUIRE(count == 2);
    count = 0;

    const auto file_path{
        comet::Append(comet::comettests::tmp_dir, COMET_TCHAR("/test8"))};

    // Count should be 0, because a file is not a directory.
    comet::ForEachDirectory(file_path, [&](comet::CTStringView) { ++count; });

    REQUIRE(count == 0);
    count = 0;

    comet::ForEachFile(file_path, [&](comet::CTStringView) { ++count; });

    REQUIRE(count == 0);
    count = 0;

    comet::ForEachFileAndDirectory(file_path,
                                   [&](comet::CTStringView) { ++count; });

    REQUIRE(count == 0);
  }

  SECTION("String operations.") {
    comet::TString test_string{"///test///"};
    comet::RemoveTrailingSlashes(test_string);
    REQUIRE(test_string == COMET_TCHAR("///test"));

    REQUIRE(comet::IsDirectory(comet::comettests::current_dir));
    REQUIRE(!comet::IsFile(comet::comettests::current_dir));

    REQUIRE(comet::GetParentPath(comet::comettests::current_dir) ==
            comet::comettests::current_dir.GenerateSubString(
                0, comet::comettests::current_dir.GetLastIndexOf(
                       COMET_TCHAR('/'))));

#ifdef COMET_WINDOWS
    REQUIRE(comet::GetNormalizedPath(COMET_TCHAR("C:\\..\\..\\.")) ==
            COMET_TCHAR("C:/"));

    REQUIRE(comet::GetNormalizedPath(COMET_TCHAR("C:\\Users\\comet\\test")) ==
            COMET_TCHAR("C:/Users/comet/test"));

    REQUIRE(comet::GetNormalizedPath(COMET_TCHAR("D:\\Users\\comet\\test")) ==
            COMET_TCHAR("D:/Users/comet/test"));

    REQUIRE(comet::GetNormalizedPath(COMET_TCHAR("C:/Users/comet/test")) ==
            COMET_TCHAR("C:/Users/comet/test"));

    REQUIRE(comet::GetNormalizedPath(
                COMET_TCHAR("C:\\..\\..\\.\\Users\\comet\\test\\..")) ==
            COMET_TCHAR("C:/Users/comet/"));

    REQUIRE(comet::GetNormalizedPath(
                COMET_TCHAR("C:\\..\\..\\.\\Users\\comet\\test\\..\\.")) ==
            COMET_TCHAR("C:/Users/comet/"));
#else
    REQUIRE(comet::GetNormalizedPath(COMET_TCHAR("/../../.")) ==
            COMET_TCHAR("/"));

    REQUIRE(comet::GetNormalizedPath(COMET_TCHAR("/home/comet/test")) ==
            COMET_TCHAR("/home/comet/test"));

    REQUIRE(comet::GetNormalizedPath(COMET_TCHAR(
                "/../.././home/comet/test/..")) == COMET_TCHAR("/home/comet/"));

    REQUIRE(comet::GetNormalizedPath(
                COMET_TCHAR("/../.././home/comet/test/../.")) ==
            COMET_TCHAR("/home/comet/"));
#endif  // COMET_WINDOWS

    const auto normalized_path{
        std::filesystem::path{COMET_TCHAR("..")}.lexically_normal()};

    REQUIRE(comet::GetNormalizedPath(COMET_TCHAR("..")) == COMET_TCHAR(".."));

    REQUIRE(comet::GetNormalizedPath(COMET_TCHAR("TEST")) ==
            COMET_TCHAR("TEST"));

    REQUIRE(comet::GetNormalizedPath(COMET_TCHAR("test/..")) ==
            COMET_TCHAR("."));

    REQUIRE(comet::GetNormalizedPath(COMET_TCHAR("test/../test")) ==
            COMET_TCHAR("test"));

    REQUIRE(comet::GetNormalizedPath(COMET_TCHAR("test/.././test")) ==
            COMET_TCHAR("test"));

    const auto file_path{
        comet::Append(comet::comettests::tmp_dir, COMET_TCHAR("/test8"))};
    const auto dir_path{
        comet::Append(comet::comettests::tmp_dir, COMET_TCHAR("/test3"))};
    const auto does_not_exist_path{comet::Append(comet::comettests::tmp_dir,
                                                 COMET_TCHAR("/DOESNOTEXIST"))};

    // For tests with absolute paths, we simply cut the beginning of the
    // string to allow the tests to run on any computer.
    auto tmp_file_path{comet::GetAbsolutePath(file_path)};
    comet::TString buffer{};
    buffer.Reserve(512);
    buffer += '/';
    buffer /= comet::comettests::test_dir;
    buffer /= COMET_TCHAR("/test8");

    REQUIRE(comet::comettests::FormatAbsolutePath(
                tmp_file_path, COMET_TCHAR('/'), 2) == buffer);
    buffer.Clear();
    buffer += '/';
    buffer /= comet::comettests::test_dir;
    buffer /= COMET_TCHAR("/test3");

    auto tmp_dir_path{comet::GetAbsolutePath(dir_path)};

    REQUIRE(comet::comettests::FormatAbsolutePath(
                tmp_dir_path, COMET_TCHAR('/'), 2) == buffer);

    auto tmp_does_not_exist_path{comet::GetAbsolutePath(does_not_exist_path)};
    buffer.Clear();
    buffer += '/';
    buffer /= comet::comettests::test_dir;
    buffer /= COMET_TCHAR("/DOESNOTEXIST");

    REQUIRE(comet::comettests::FormatAbsolutePath(
                tmp_does_not_exist_path, COMET_TCHAR('/'), 2) == buffer);

    REQUIRE(comet::GetRelativePath(COMET_TCHAR("videos"),
                                   COMET_TCHAR("my_documents/videos")) ==
            COMET_TCHAR("../../videos"));

    REQUIRE(comet::GetRelativePath(COMET_TCHAR("my_documents/videos"),
                                   COMET_TCHAR("my_documents")) ==
            COMET_TCHAR("videos"));

    REQUIRE(comet::GetRelativePath(COMET_TCHAR("my_documents"),
                                   COMET_TCHAR("my_documents/videos")) ==
            COMET_TCHAR(".."));

    REQUIRE(comet::GetRelativePath(COMET_TCHAR("my_documents/videos"),
                                   COMET_TCHAR("my_documents/videos")) ==
            COMET_TCHAR("."));

    REQUIRE(comet::GetRelativePath(COMET_TCHAR("my_documents/../../other"),
                                   COMET_TCHAR("my_documents/../videos")) ==
            COMET_TCHAR("../../other"));

    REQUIRE(comet::GetRelativePath(file_path) ==
            comet::Append(comet::comettests::test_dir, COMET_TCHAR("/test8")));

    REQUIRE(comet::GetRelativePath(dir_path) ==
            comet::Append(comet::comettests::test_dir, COMET_TCHAR("/test3")));

    REQUIRE(comet::GetRelativePath(does_not_exist_path) ==
            comet::Append(comet::comettests::test_dir,
                          COMET_TCHAR("/DOESNOTEXIST")));

    tmp_file_path = comet::GetDirectoryPath(file_path);

    REQUIRE(comet::comettests::FormatAbsolutePath(tmp_file_path,
                                                  COMET_TCHAR('/'), 1) ==
            COMET_TCHAR("/") + comet::TString{comet::comettests::test_dir});

    tmp_dir_path = comet::GetDirectoryPath(dir_path);

    REQUIRE(comet::comettests::FormatAbsolutePath(tmp_dir_path,
                                                  COMET_TCHAR('/'), 2) ==
            COMET_TCHAR("/") + comet::Append(comet::comettests::test_dir,
                                             COMET_TCHAR("/test3")));

    tmp_does_not_exist_path = comet::GetDirectoryPath(does_not_exist_path);

    REQUIRE(comet::comettests::FormatAbsolutePath(tmp_does_not_exist_path,
                                                  COMET_TCHAR('/'),
                                                  1) == COMET_TCHAR(""));

    REQUIRE(comet::GetName(file_path) == COMET_TCHAR("test8"));
    REQUIRE(comet::GetName(dir_path) == COMET_TCHAR("test3"));
    REQUIRE(comet::GetName(does_not_exist_path) == COMET_TCHAR("DOESNOTEXIST"));

    REQUIRE(comet::GetExtension(file_path) == COMET_TCHAR(""));
    REQUIRE(comet::GetExtension(file_path) == COMET_TCHAR(""));
    REQUIRE(comet::GetExtension(COMET_TCHAR("/test/test1.txt")) ==
            COMET_TCHAR("txt"));

    REQUIRE(comet::GetExtension(COMET_TCHAR("/test/test1.txt.mp3")) ==
            COMET_TCHAR("mp3"));

    REQUIRE(comet::GetExtension(COMET_TCHAR("/test/test1.txt.MP3")) ==
            COMET_TCHAR("mp3"));

    comet::TString replace_extension_path{"/test/test1.txt.MP3"};
    comet::ReplaceExtension(COMET_TCHAR("fla"), replace_extension_path);

    REQUIRE(replace_extension_path == COMET_TCHAR("/test/test1.txt.fla"));

    REQUIRE(comet::GetExtension(does_not_exist_path) == COMET_TCHAR(""));

    REQUIRE(comet::IsRelative(COMET_TCHAR("../test")));
#ifdef COMET_WINDOWS
    REQUIRE(!comet::IsRelative(COMET_TCHAR("C://test1/test2/test3")));
    REQUIRE(comet::IsAbsolute(COMET_TCHAR("C://test1/test2/test3")));
#endif  // COMET_WINDOWS
#ifdef COMET_UNIX
    REQUIRE(!comet::IsRelative(COMET_TCHAR("/test1/test2/test3")));
    REQUIRE(comet::IsAbsolute(COMET_TCHAR("/test1/test2/test3")));
#endif  // COMET_UNIX
    REQUIRE(!comet::IsAbsolute(COMET_TCHAR("../test")));
  }

  SECTION("State operations.") {
    const auto file_path{
        comet::Append(comet::comettests::tmp_dir, COMET_TCHAR("/test8"))};
    const auto dir_path{
        comet::Append(comet::comettests::tmp_dir, COMET_TCHAR("/test3"))};
    const auto does_not_exist{comet::Append(comet::comettests::tmp_dir,
                                            COMET_TCHAR("/DOESNOTEXIST"))};

    REQUIRE(!comet::IsDirectory(file_path));
    REQUIRE(comet::IsFile(file_path));
    REQUIRE(comet::Exists(file_path));

    REQUIRE(comet::IsDirectory(dir_path));
    REQUIRE(!comet::IsFile(dir_path));
    REQUIRE(comet::Exists(dir_path));

    REQUIRE(!comet::IsDirectory(does_not_exist));
    REQUIRE(!comet::IsFile(does_not_exist));
    REQUIRE(!comet::IsFile(does_not_exist));

    const auto empty_directory_path{
        comet::Append(comet::comettests::tmp_dir, COMET_TCHAR("empty_dir"))};
    const auto non_empty_directory_path{comet::Append(
        comet::comettests::tmp_dir, COMET_TCHAR("non_empty_dir"))};

    const auto empty_file_path{
        comet::Append(non_empty_directory_path, COMET_TCHAR("empty_file"))};
    const auto non_empty_file_path{
        comet::Append(non_empty_directory_path, COMET_TCHAR("non_empty_file"))};

    comet::CreateDirectory(empty_directory_path);
    comet::CreateDirectory(non_empty_directory_path);

    comet::CreateFile(empty_file_path);
    comet::CreateFile(non_empty_file_path);

    REQUIRE(WriteStrToFile(non_empty_file_path, "Hello World"));

    REQUIRE(comet::IsPathEmpty(empty_directory_path));
    REQUIRE(!comet::IsPathEmpty(non_empty_directory_path));
    REQUIRE(comet::IsPathEmpty(empty_file_path));
    REQUIRE(!comet::IsPathEmpty(non_empty_file_path));
  }

  SECTION("Delete operations.") {
    REQUIRE(!comet::Remove(comet::comettests::tmp_dir));
    REQUIRE(comet::Remove(comet::comettests::tmp_dir, true));
  }
}
TEST_CASE("Paths release scoped scratch buffers",
          "[comet::filesystem]") {
  using namespace comet;

  class ScratchTracker final : public memory::Allocator {
   public:
    ScratchTracker() { memory::AttachScratchAllocator(this); }
    ~ScratchTracker() override { memory::DetachScratchAllocator(); }

    void* AllocateAligned(usize size, memory::Alignment alignment) override {
      ++allocations;
      return allocator_.AllocateAligned(size, alignment);
    }

    void Deallocate(void* ptr) override {
      ++deallocations;
      allocator_.Deallocate(ptr);
    }

    usize allocations{0};
    usize deallocations{0};

   private:
    memory::SystemAllocator allocator_{};
  };

  ScratchTracker scratch{};
  SECTION("Filesystem paths") {
    REQUIRE(GetNormalizedPath(COMET_TCHAR("path")) == COMET_TCHAR("path"));
    REQUIRE(scratch.allocations == 0);

    const TString path{kMaxPathLength, COMET_TCHAR('a')};
    REQUIRE(GetNormalizedPath(path) == path);
    REQUIRE(scratch.allocations == 1);
    REQUIRE(scratch.deallocations == 1);
  }

  SECTION("Native paths are borrowed") {
    const auto* path{COMET_TCHAR("native/path")};
    const TmpTCharBuffer buffer{path, GetLength(path)};
    REQUIRE(buffer.GetView().GetCTStr() == path);
    REQUIRE(scratch.allocations == 0);
  }

  SECTION("Converted paths use inline storage or scoped scratch") {
#ifdef COMET_WIDE_TCHAR
    using SourceChar = schar;
#else
    using SourceChar = wchar;
#endif
    const auto count{TmpTCharBuffer::kInlineCapacity};
    const std::basic_string<SourceChar> small(count - 1,
                                             static_cast<SourceChar>('a'));
    const std::basic_string<SourceChar> large(count,
                                             static_cast<SourceChar>('b'));
    const TmpTCharBuffer inline_buffer{small.c_str(), small.size()};
    REQUIRE(inline_buffer.GetView().GetLength() == count - 1);
    REQUIRE(GetLength(inline_buffer.GetView().GetCTStr()) == count - 1);
    REQUIRE(scratch.allocations == 0);

    {
      const TmpTCharBuffer scratch_buffer{large.c_str(), large.size()};
      const auto path{scratch_buffer.GetView()};
      REQUIRE(path.GetLength() == count);
      REQUIRE(GetLength(path.GetCTStr()) == count);
      REQUIRE(path[count - 1] == COMET_TCHAR('b'));
      REQUIRE(inline_buffer.GetView()[count - 2] == COMET_TCHAR('a'));
      REQUIRE(scratch.allocations == 1);
      REQUIRE(scratch.deallocations == 0);
    }

    REQUIRE(scratch.deallocations == 1);
  }
}
