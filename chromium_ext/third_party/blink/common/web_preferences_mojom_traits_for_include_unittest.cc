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

#include <cstdint>
#include <string>

#include "base/strings/string_util.h"
#include "mojo/public/cpp/test_support/test_utils.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/blink/public/common/web_preferences/web_preferences.h"
#include "third_party/blink/public/mojom/webpreferences/web_preferences.mojom.h"

namespace blink {
namespace web_pref {
namespace {

WebPreferences BuildSampleWebPreferences() {
  WebPreferences prefs;
  prefs.default_font_size = 20;
  prefs.minimum_font_size = 8;
  prefs.javascript_enabled = true;
  prefs.images_enabled = false;
  prefs.default_encoding = "utf-8";
#if BUILDFLAG(ARKWEB_AI)
  prefs.image_analyzer_enabled = true;
  prefs.arkweb_agent_enabled = true;
  prefs.agent_need_highlight = true;
#endif
#if BUILDFLAG(ARKWEB_INPUT_EVENTS)
  prefs.hide_vertical_scrollbars = true;
  prefs.hide_horizontal_scrollbars = true;
  prefs.scroll_enabled = false;
  prefs.is_compatible_converting_enabled = true;
#endif
#if BUILDFLAG(ARKWEB_ZOOM)
  prefs.text_zoom_factor = 1.5;
#endif
#if BUILDFLAG(ARKWEB_SCROLLBAR)
  prefs.scrollbar_color = 0xAABBCCDDu;
#endif
#if BUILDFLAG(ARKWEB_CARET_COLOR)
  prefs.caret_color = 0x11223344u;
#endif
#if BUILDFLAG(ARKWEB_MEDIA_CAST)
  prefs.cast_enabled = true;
#endif
#if BUILDFLAG(ARKWEB_SYNC_RENDER)
  // draw_mode is a boolean-semantics preference on the wire (the mojom
  // field is a 1-bit flag), so only 0/1 survive the round trip.
  prefs.draw_mode = 1;
#endif
#if BUILDFLAG(ARKWEB_CSS_FONT)
  prefs.font_weight_scale = 1.25;
#endif
#if BUILDFLAG(ARKWEB_ACTIVE_POLICY)
  prefs.delay_for_background_tab_freezing =
      base::Seconds(11).InMilliseconds();
#endif
#if BUILDFLAG(ARKWEB_PINCH_SMOOTH)
  prefs.pinch_smooth_mode = 1;
#endif
#if BUILDFLAG(ARKWEB_COPY_OPTION)
  prefs.copy_option = mojom::CopyOptionMode::LOCAL_DEVICE;
#endif
#if BUILDFLAG(ARKWEB_FOCUS)
  prefs.gesture_focus_mode = 1;
#endif
#if BUILDFLAG(ARKWEB_EXT_FREE_COPY)
  prefs.contextmenu_customization_enabled = true;
#endif
#if BUILDFLAG(ARKWEB_CUSTOM_VIDEO_PLAYER)
  prefs.custom_video_player_enable = true;
  prefs.custom_video_player_overlay = true;
#endif
#if BUILDFLAG(ARKWEB_FULLSCREEN_VIDEO_OVERLAY)
  prefs.fullscreen_video_overlay_enable = true;
#endif
#if BUILDFLAG(ARKWEB_MEDIA_CAPABILITIES_ENHANCE)
  prefs.usage_scenario = 3;
#endif
#if BUILDFLAG(ARKWEB_VIDEO_ASSISTANT)
  prefs.video_assistant_enabled = true;
  prefs.custom_media_player_enabled = true;
#endif
#if BUILDFLAG(ARKWEB_ERROR_PAGE)
  prefs.error_page_enabled = true;
  prefs.subframe_error_page_enabled = true;
#endif
#if BUILDFLAG(ARKWEB_BFCACHE)
  prefs.media_resume_from_bfcache_page = true;
#endif
#if BUILDFLAG(ARKWEB_CLIPBOARD)
  prefs.clipboard_site_permission_enabled = true;
#endif
#if BUILDFLAG(ARKWEB_NIGHT_MODE)
  prefs.night_mode_enabled = true;
  prefs.turn_image_gray = true;
  prefs.turn_all_gray = true;
  prefs.not_process_images = true;
#endif
#if BUILDFLAG(ARKWEB_PASSWORD_AUTOFILL)
  prefs.is_autofill_enabled = true;
#endif
#if BUILDFLAG(ARKWEB_MENU)
  prefs.smart_edge_state = 1;
#endif
#if BUILDFLAG(ARKWEB_DRAG_DROP)
  prefs.is_drag_enabled = true;
#endif
  return prefs;
}

}  // namespace

// Round trip of WebPreferences through the mojo traits must succeed and
// keep the ext fields managed by the for-include file unchanged.
TEST(WebPreferencesMojomTraitsExtTest, SerializeAndDeserialize_RoundTrip) {
  WebPreferences in = BuildSampleWebPreferences();
  WebPreferences out;
  ASSERT_TRUE(mojo::test::SerializeAndDeserialize<mojom::WebPreferences>(
      in, out));

  EXPECT_EQ(in.default_font_size, out.default_font_size);
  EXPECT_EQ(in.minimum_font_size, out.minimum_font_size);
  EXPECT_EQ(in.javascript_enabled, out.javascript_enabled);
  EXPECT_EQ(in.images_enabled, out.images_enabled);
  EXPECT_EQ(in.default_encoding, out.default_encoding);

#if BUILDFLAG(ARKWEB_AI)
  EXPECT_EQ(in.image_analyzer_enabled, out.image_analyzer_enabled);
  EXPECT_EQ(in.arkweb_agent_enabled, out.arkweb_agent_enabled);
  EXPECT_EQ(in.agent_need_highlight, out.agent_need_highlight);
#endif
#if BUILDFLAG(ARKWEB_INPUT_EVENTS)
  EXPECT_EQ(in.hide_vertical_scrollbars, out.hide_vertical_scrollbars);
  EXPECT_EQ(in.hide_horizontal_scrollbars, out.hide_horizontal_scrollbars);
  EXPECT_EQ(in.scroll_enabled, out.scroll_enabled);
  EXPECT_EQ(in.is_compatible_converting_enabled,
            out.is_compatible_converting_enabled);
#endif
#if BUILDFLAG(ARKWEB_ZOOM)
  EXPECT_DOUBLE_EQ(in.text_zoom_factor, out.text_zoom_factor);
#endif
#if BUILDFLAG(ARKWEB_SCROLLBAR)
  EXPECT_EQ(in.scrollbar_color, out.scrollbar_color);
#endif
#if BUILDFLAG(ARKWEB_CARET_COLOR)
  EXPECT_EQ(in.caret_color, out.caret_color);
#endif
#if BUILDFLAG(ARKWEB_MEDIA_CAST)
  EXPECT_EQ(in.cast_enabled, out.cast_enabled);
#endif
#if BUILDFLAG(ARKWEB_SYNC_RENDER)
  EXPECT_EQ(in.draw_mode, out.draw_mode);
  EXPECT_EQ(out.draw_mode, 1);
#endif
#if BUILDFLAG(ARKWEB_CSS_FONT)
  EXPECT_DOUBLE_EQ(in.font_weight_scale, out.font_weight_scale);
#endif
#if BUILDFLAG(ARKWEB_ACTIVE_POLICY)
  EXPECT_EQ(in.delay_for_background_tab_freezing,
            out.delay_for_background_tab_freezing);
#endif
#if BUILDFLAG(ARKWEB_PINCH_SMOOTH)
  EXPECT_EQ(in.pinch_smooth_mode, out.pinch_smooth_mode);
#endif
#if BUILDFLAG(ARKWEB_COPY_OPTION)
  EXPECT_EQ(in.copy_option, out.copy_option);
#endif
#if BUILDFLAG(ARKWEB_FOCUS)
  EXPECT_EQ(in.gesture_focus_mode, out.gesture_focus_mode);
#endif
#if BUILDFLAG(ARKWEB_EXT_FREE_COPY)
  EXPECT_EQ(in.contextmenu_customization_enabled,
            out.contextmenu_customization_enabled);
#endif
#if BUILDFLAG(ARKWEB_CUSTOM_VIDEO_PLAYER)
  EXPECT_EQ(in.custom_video_player_enable, out.custom_video_player_enable);
  EXPECT_EQ(in.custom_video_player_overlay, out.custom_video_player_overlay);
#endif
#if BUILDFLAG(ARKWEB_FULLSCREEN_VIDEO_OVERLAY)
  EXPECT_EQ(in.fullscreen_video_overlay_enable,
            out.fullscreen_video_overlay_enable);
#endif
#if BUILDFLAG(ARKWEB_MEDIA_CAPABILITIES_ENHANCE)
  EXPECT_EQ(in.usage_scenario, out.usage_scenario);
#endif
#if BUILDFLAG(ARKWEB_VIDEO_ASSISTANT)
  EXPECT_EQ(in.video_assistant_enabled, out.video_assistant_enabled);
  EXPECT_EQ(in.custom_media_player_enabled, out.custom_media_player_enabled);
#endif
#if BUILDFLAG(ARKWEB_ERROR_PAGE)
  EXPECT_EQ(in.error_page_enabled, out.error_page_enabled);
  EXPECT_EQ(in.subframe_error_page_enabled, out.subframe_error_page_enabled);
#endif
#if BUILDFLAG(ARKWEB_BFCACHE)
  EXPECT_EQ(in.media_resume_from_bfcache_page,
            out.media_resume_from_bfcache_page);
#endif
#if BUILDFLAG(ARKWEB_CLIPBOARD)
  EXPECT_EQ(in.clipboard_site_permission_enabled,
            out.clipboard_site_permission_enabled);
#endif
#if BUILDFLAG(ARKWEB_NIGHT_MODE)
  EXPECT_EQ(in.night_mode_enabled, out.night_mode_enabled);
  EXPECT_EQ(in.turn_image_gray, out.turn_image_gray);
  EXPECT_EQ(in.turn_all_gray, out.turn_all_gray);
  EXPECT_EQ(in.not_process_images, out.not_process_images);
#endif
#if BUILDFLAG(ARKWEB_PASSWORD_AUTOFILL)
  EXPECT_EQ(in.is_autofill_enabled, out.is_autofill_enabled);
#endif
#if BUILDFLAG(ARKWEB_MENU)
  EXPECT_EQ(in.smart_edge_state, out.smart_edge_state);
#endif
#if BUILDFLAG(ARKWEB_DRAG_DROP)
  EXPECT_EQ(in.is_drag_enabled, out.is_drag_enabled);
#endif
}

// Default constructed preferences must survive the round trip. This covers
// the Read success path with default ext values on the device build flags.
TEST(WebPreferencesMojomTraitsExtTest, SerializeAndDeserialize_DefaultPrefs) {
  WebPreferences in;
  WebPreferences out;
  ASSERT_TRUE(mojo::test::SerializeAndDeserialize<mojom::WebPreferences>(
      in, out));
  // Struct defaults must survive the round trip: image_analyzer_enabled
  // defaults to true, hide_vertical_scrollbars to false.
  EXPECT_EQ(out.image_analyzer_enabled, true);
  EXPECT_EQ(out.hide_vertical_scrollbars, false);
}

}  // namespace web_pref
}  // namespace blink
