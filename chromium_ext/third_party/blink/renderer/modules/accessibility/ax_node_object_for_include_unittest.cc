/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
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

#include <string>

namespace blink {
namespace test {

// These tests exercise AXNodeObject::GetContentEditableValueWithoutPlaceholderBR()
// (implemented in ax_node_object_for_include.cc) through the public
// AXObject::SlowGetValueForControlIncludingContentEditable() entry point.
TEST_F(AccessibilityTest, ContentEditableValue_EmptyContent_ReturnsEmpty) {
  SetBodyInnerHTML(R"HTML(
      <div id="ce" contenteditable></div>)HTML");

  const AXObject* ce = GetAXObjectByElementId("ce");
  ASSERT_NE(nullptr, ce);
  EXPECT_EQ("", ce->SlowGetValueForControlIncludingContentEditable());
}

TEST_F(AccessibilityTest, ContentEditableValue_PlainText_ReturnsText) {
  SetBodyInnerHTML(R"HTML(
      <div id="ce" contenteditable>Hello</div>)HTML");

  const AXObject* ce = GetAXObjectByElementId("ce");
  ASSERT_NE(nullptr, ce);
  EXPECT_EQ("Hello", ce->SlowGetValueForControlIncludingContentEditable());
}

TEST_F(AccessibilityTest,
       ContentEditableValue_NonPlaceholderBR_KeepsBlockNewline) {
  SetBodyInnerHTML(R"HTML(
      <div id="ce" contenteditable>a<br>b</div>)HTML");

  const AXObject* ce = GetAXObjectByElementId("ce");
  ASSERT_NE(nullptr, ce);
  EXPECT_EQ("a\nb", ce->SlowGetValueForControlIncludingContentEditable());
}

TEST_F(AccessibilityTest,
       ContentEditableValue_PlaceholderBR_DropsPhantomNewline) {
  SetBodyInnerHTML(R"HTML(
      <div id="ce" contenteditable><div><br></div></div>)HTML");

  const AXObject* ce = GetAXObjectByElementId("ce");
  ASSERT_NE(nullptr, ce);
  EXPECT_EQ("", ce->SlowGetValueForControlIncludingContentEditable());
}

TEST_F(AccessibilityTest,
       ContentEditableValue_TextNodeWithNewline_StripsNewline) {
  SetBodyInnerHTML(R"HTML(
      <div id="ce" contenteditable style="white-space: pre">a
b</div>)HTML");

  const AXObject* ce = GetAXObjectByElementId("ce");
  ASSERT_NE(nullptr, ce);
  EXPECT_EQ("a\nb", ce->SlowGetValueForControlIncludingContentEditable());
}

TEST_F(AccessibilityTest, ContentEditableValue_HiddenChild_Skipped) {
  SetBodyInnerHTML(R"HTML(
      <div id="ce" contenteditable>visible<span style="visibility:hidden">hidden</span></div>)HTML");

  const AXObject* ce = GetAXObjectByElementId("ce");
  ASSERT_NE(nullptr, ce);
  EXPECT_EQ("visible", ce->SlowGetValueForControlIncludingContentEditable());
}

TEST_F(AccessibilityTest,
       ContentEditableValue_TooDeep_FallsBackToInnerText) {
  std::string html = "<div id=\"ce\" contenteditable>root";
  for (int i = 0; i < 25; ++i) {
    html += "<div>";
  }
  html += "leaf";
  for (int i = 0; i < 25; ++i) {
    html += "</div>";
  }
  html += "</div>";
  SetBodyInnerHTML(html.c_str());

  const AXObject* ce = GetAXObjectByElementId("ce");
  ASSERT_NE(nullptr, ce);
  ASSERT_NE(nullptr, ce->GetElement());
  EXPECT_EQ(ce->GetElement()->GetInnerTextWithoutUpdate(),
            ce->SlowGetValueForControlIncludingContentEditable());
}

TEST_F(AccessibilityTest,
       ContentEditableValue_TooManyChildren_FallsBackToInnerText) {
  std::string html = "<div id=\"ce\" contenteditable>root";
  for (int i = 0; i < 205; ++i) {
    html += "<span></span>";
  }
  html += "</div>";
  SetBodyInnerHTML(html.c_str());

  const AXObject* ce = GetAXObjectByElementId("ce");
  ASSERT_NE(nullptr, ce);
  ASSERT_NE(nullptr, ce->GetElement());
  EXPECT_EQ(ce->GetElement()->GetInnerTextWithoutUpdate(),
            ce->SlowGetValueForControlIncludingContentEditable());
}

TEST_F(AccessibilityTest, ContentEditableValue_DisplayNoneChild_Skipped) {
  SetBodyInnerHTML(R"HTML(
      <div id="ce" contenteditable>visible<span style="display:none">hidden</span></div>)HTML");

  const AXObject* ce = GetAXObjectByElementId("ce");
  ASSERT_NE(nullptr, ce);
  EXPECT_EQ("visible", ce->SlowGetValueForControlIncludingContentEditable());
}

TEST_F(AccessibilityTest, ContentEditableValue_EmptyLayoutText_Skipped) {
  SetBodyInnerHTML(R"HTML(
      <div id="ce" contenteditable>a<span>   </span></div>)HTML");

  const AXObject* ce = GetAXObjectByElementId("ce");
  ASSERT_NE(nullptr, ce);
  EXPECT_EQ("a", ce->SlowGetValueForControlIncludingContentEditable());
}

TEST_F(AccessibilityTest,
       ContentEditableValue_TrailingBlockNewline_Preserved) {
  SetBodyInnerHTML(R"HTML(
      <div id="ce" contenteditable><div>a</div><br></div>)HTML");

  const AXObject* ce = GetAXObjectByElementId("ce");
  ASSERT_NE(nullptr, ce);
  ASSERT_NE(nullptr, ce->GetElement());
  EXPECT_EQ(ce->GetElement()->GetInnerTextWithoutUpdate(),
            ce->SlowGetValueForControlIncludingContentEditable());
}

}  // namespace test
}  // namespace blink
