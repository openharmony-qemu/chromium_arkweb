/*
* Copyright (c) 2025 Huawei Device Co., Ltd.
* Licensed under the Apache License, Version 2.0 (the "License");
* you may not use this file except in compliance with the License.
* You may obtain a copy of the License at
*
*     http://www.apache.org/licenses/LICENSE-2.0
*
* Unless required by applicable law or agreed to in writing, software
* distributed under the License is distributed on an "AS IS" BASIS,
* WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
* See the License for the specific language governing permissions and
* limitations under the License.
*/
#include "base/logging.h"

#include "arkweb/chromium_ext/content/public/common/content_switches_ext.h"
#include "base/command_line.h"
#include "content/public/common/content_switches.h"

static bool SetUserDataDirForArkweb(const base::FilePath& user_data_dir,
                                    bool is_separation) {
  // This helper may be invoked several times. Later invocations can receive
  // an already overridden directory (for example .../files/__arkweb) as
  // user_data_dir; appending the tag to that value would produce a nested
  // wrong path. Always derive the layout from the original --user-data-dir
  // switch when it is available.
  base::FilePath base_dir = user_data_dir;
  const base::CommandLine* command_line =
      base::CommandLine::ForCurrentProcess();
  if (command_line != nullptr) {
    const base::FilePath from_switch =
        command_line->GetSwitchValuePath(::switches::kUserDataDir);
    if (!from_switch.empty()) {
      base_dir = from_switch;
    }
  }

  std::string data_dir_suffix;
  if (command_line != nullptr) {
    data_dir_suffix = command_line->GetSwitchValueASCII(switches::kDataDirSuffix);
  }
  // A data directory suffix always implies the separated (files/__arkweb)
  // layout, regardless of what the caller passed in is_separation. The
  // nweb side computes target_data_dir with the same rule.
  const bool separation = is_separation || !data_dir_suffix.empty();
  const std::string web_data_tag_base = separation ? "files/__arkweb" : "cache/web";
  const std::string web_data_tag =
      data_dir_suffix.empty() ? web_data_tag_base
                              : web_data_tag_base + "_" + data_dir_suffix;

  base::FilePath cache_web_data_dir;
  if (!base_dir.empty() &&
      base_dir.MaybeAsASCII().find(web_data_tag) == std::string::npos) {
    cache_web_data_dir = base_dir.Append(web_data_tag);
  }
  const bool cache_web_directory_valid =
      !cache_web_data_dir.empty() &&
      base::PathService::OverrideAndCreateIfNeeded(
          chrome::DIR_USER_DATA, cache_web_data_dir, false, true);

  if (!cache_web_data_dir.empty()) {
    base::PathService::OverrideAndCreateIfNeeded(
        base::DIR_USER_DATA, cache_web_data_dir, false, true);
  }
  // suffix was appended to the process command line. Derived from the same
  // --user-data-dir switch as nweb_impl's target_cache_dir so that the two
  // computations stay consistent even when the application base directory
  // differs (e.g. app clone scenarios). Skipped for child processes where
  // the suffix switch is absent.
  if (!data_dir_suffix.empty() && !base_dir.empty()) {
    base::FilePath cache_dir = base_dir.Append(
        "cache/web_" + data_dir_suffix);
    base::PathService::OverrideAndCreateIfNeeded(
        base::DIR_CACHE, cache_dir, false, true);
  }

  bool specified_directory_was_invalid = false;
  if (!cache_web_directory_valid) {
    specified_directory_was_invalid =
        !base_dir.empty() &&
        !base::PathService::OverrideAndCreateIfNeeded(
            chrome::DIR_USER_DATA, base_dir, false, true);

    if (!base_dir.empty()) {
      base::PathService::OverrideAndCreateIfNeeded(
          base::DIR_USER_DATA, base_dir, false, true);
    }
  }
  return specified_directory_was_invalid;
}
