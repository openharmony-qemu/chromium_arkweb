// Copyright (c) 2026 Huawei Device Co., Ltd.
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

enum PageContextField { "innerText", "annotatedPageContent", "metadata" };
enum ImageDataType { "screenshot", "pdf" };
enum PageContextErrorCode {
  "invalid_argument", "permission_denied", "tab_not_found", "document_changed",
  "quota_exceeded", "timeout", "service_unavailable", "collection_failed",
  "size_limit_exceeded", "resource_exhausted", "unsupported_content"
};
enum PageContextOmissionReason {
  "collection_failed", "size_limit_exceeded", "resource_exhausted", "timeout",
  "unsupported_content", "service_unavailable"
};

dictionary PageContextOptions {
  // Omit to collect all fields. Empty lists are invalid; duplicates are ignored.
  sequence<PageContextField> fields;
};

dictionary ImageDataOptions {
  // PDF saves the current loaded document through the native PDF engine.
  required ImageDataType type;
};

dictionary PageContextOmission {
  required PageContextField field;
  required PageContextOmissionReason reason;
};

dictionary PageFrame {
  required DOMString id;
  DOMString parentId;
  required boolean accessible;
  DOMString documentId;
};

dictionary PageContentNode {
  required DOMString id;
  DOMString parentId;
  required DOMString frameId;
  required DOMString role;
  required DOMString label;
  DOMString value;
  DOMString text;
  required boolean interactive;
  required boolean disabled;
  required boolean redacted;
  // Native checkbox/radio state; independent of its submitted value.
  boolean checked;
};

dictionary AnnotatedPageContent {
  required sequence<PageContentNode> nodes;
  required sequence<PageFrame> frames;
};

dictionary PageMetaTag {
  required DOMString name;
  required DOMString content;
};

dictionary PageFrameMetadata {
  required DOMString url;
  required sequence<PageMetaTag> metaTags;
};

dictionary PageMetadata {
  required DOMString title;
  required DOMString origin;
  required sequence<PageFrameMetadata> frames;
};

dictionary PageInnerText {
  required DOMString text;
  required boolean truncated;
};

dictionary PageContextResult {
  required long tabId;
  // Document-local identity, never an authorization capability.
  required DOMString documentId;
  // Unix milliseconds when collection finishes.
  required double capturedAt;
  PageInnerText innerText;
  AnnotatedPageContent annotatedPageContent;
  PageMetadata metadata;
  required sequence<PageContextOmission> omissions;
};

dictionary ImageDataResult {
  required long tabId;
  required DOMString documentId;
  required double capturedAt;
  required ImageDataType type;
  required DOMString mimeType;
  required DOMString dataBase64;
  long width;
  long height;
  long pageCount;
};

// Read-only native snapshots, subject to explicit page access and product policy.
[implemented_in="arkweb/chromium_ext/chrome/browser/extensions/api/hwext/page_context_api.h"]
interface HwextPageContext {
  // Failed components appear in omissions. If all components fail, rejects.
  // Global document/permission invalidation rejects. Deadline: 30 seconds.
  // |PromiseValue|: result
  static Promise<PageContextResult> getPageContext(
      long tabId, optional PageContextOptions options);
  // Webpage PNG masks sensitive fields. PDF content is returned without redaction.
  // |PromiseValue|: result
  static Promise<ImageDataResult> getImageData(long tabId, ImageDataOptions options);
};

partial interface Hwext {
  static attribute HwextPageContext pageContext;
};

partial interface Browser {
  static attribute Hwext hwext;
};
