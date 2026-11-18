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

#include "echo_ai_language_model_ohos.h"

#include <memory>
#include <utility>

#include "base/base_paths.h"
#include "base/files/file_util.h"
#include "base/functional/callback.h"
#include "base/json/json_reader.h"
#include "base/run_loop.h"
#include "base/test/bind.h"
#include "base/test/scoped_path_override.h"
#include "content/browser/site_instance_impl.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_delegate.h"
#include "content/public/test/test_browser_context.h"
#include "content/test/test_web_contents.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/blink/public/mojom/ai/ai_language_model.mojom.h"
#include "third_party/blink/public/mojom/ai/model_streaming_responder.mojom.h"
#include "echo_ai_manager_ohos.h"

namespace content {

std::string WriteAudioDataToFile(
    const ::on_device_model::mojom::AudioDataPtr& audio_data,
    std::string uuid);

namespace {

using ::blink::mojom::AILanguageCode;
using ::blink::mojom::AILanguageCodePtr;
using ::blink::mojom::AILanguageModelPrompt;
using ::blink::mojom::AILanguageModelPromptContent;
using ::blink::mojom::AILanguageModelPromptRole;
using ::blink::mojom::AILanguageModelPromptType;
using ::blink::mojom::AILanguageModelSamplingParams;
using ::blink::mojom::AILanguageModelExpected;
using ::blink::mojom::AILanguageModelPromptPtr;
using ::blink::mojom::AILanguageModelPromptContentPtr;
using ::blink::mojom::AILanguageModelExpectedPtr;

constexpr char kInput[] = "test input";
constexpr char kContext[] = "test context";

class MockWebContentsDelegate : public WebContentsDelegate {
 public:
  MockWebContentsDelegate() = default;
  ~MockWebContentsDelegate() override = default;

  void OnCreateAISession(AISessionType type,
                         const std::string& uuid,
                         const std::string& input,
                         AISessionCallback callback) override {
    on_create_ai_session_called_ = true;
    type_ = type;
    uuid_ = uuid;
    input_ = input;
    if (callback) {
      std::move(callback).Run(create_session_result_, "");
    }
  }

  void SetCreateSessionResult(AISessionResultType result) {
    create_session_result_ = result;
  }

  void OnExecuteAIAction(AISessionType type,
                         const std::string& uuid,
                         const std::string& input,
                         AISessionCallback callback) override {
    on_execute_ai_action_called_ = true;
    execute_type_ = type;
    execute_uuid_ = uuid;
    execute_input_ = input;
    if (callback) {
      std::move(callback).Run(AISessionResultType::SUCCESS, "");
    }
  }

  void OnDestroyAISession(AISessionType type, const std::string& uuid) override {
    on_destroy_ai_session_called_ = true;
    destroy_type_ = type;
  }

  bool on_create_ai_session_called_ = false;
  bool on_execute_ai_action_called_ = false;
  bool on_destroy_ai_session_called_ = false;
  AISessionType type_;
  AISessionType execute_type_;
  AISessionType destroy_type_;
  AISessionResultType create_session_result_ = AISessionResultType::SUCCESS;
  std::string uuid_;
  std::string input_;
  std::string execute_uuid_;
  std::string execute_input_;
};

class MockModelStreamingResponder : public blink::mojom::ModelStreamingResponder {
 public:
  MockModelStreamingResponder() = default;
  ~MockModelStreamingResponder() override = default;

  mojo::PendingRemote<blink::mojom::ModelStreamingResponder> BindRemote() {
    return receiver_.BindNewPipeAndPassRemote();
  }

  void OnStreaming(const std::string& content) override {
    streaming_content_ += content;
  }

  void OnCompletion(
      blink::mojom::ModelExecutionContextInfoPtr context_info) override {
    on_completion_called_ = true;
    if (context_info) {
      context_info_ = context_info.Clone();
    }
  }

  void OnError(blink::mojom::ModelStreamingResponseStatus status,
               blink::mojom::QuotaErrorInfoPtr quota_error_info) override {
    on_error_called_ = true;
    error_status_ = status;
  }

  void OnQuotaOverflow() override {}

  bool on_completion_called_ = false;
  bool on_error_called_ = false;
  std::string streaming_content_;
  blink::mojom::ModelStreamingResponseStatus error_status_;
  blink::mojom::ModelExecutionContextInfoPtr context_info_;

 private:
  mojo::Receiver<blink::mojom::ModelStreamingResponder> receiver_{this};
};

class MockAIManagerCreateLanguageModelClient
    : public blink::mojom::AIManagerCreateLanguageModelClient {
 public:
  MockAIManagerCreateLanguageModelClient() = default;
  ~MockAIManagerCreateLanguageModelClient() override = default;

  mojo::PendingRemote<blink::mojom::AIManagerCreateLanguageModelClient>
  BindRemote() {
    return receiver_.BindNewPipeAndPassRemote();
  }

  void OnResult(
      mojo::PendingRemote<blink::mojom::AILanguageModel> language_model_remote,
      blink::mojom::AILanguageModelInstanceInfoPtr info) override {
    on_result_called_ = true;
    if (info) {
      info_ = info.Clone();
    }
  }

  void OnError(blink::mojom::AIManagerCreateClientError error,
               blink::mojom::QuotaErrorInfoPtr quota_error_info) override {
    on_error_called_ = true;
    error_ = error;
  }

  bool on_result_called_ = false;
  bool on_error_called_ = false;
  blink::mojom::AIManagerCreateClientError error_;
  blink::mojom::AILanguageModelInstanceInfoPtr info_;

 private:
  mojo::Receiver<blink::mojom::AIManagerCreateLanguageModelClient> receiver_{
      this};
};

AILanguageModelPromptPtr CreateTextPrompt(AILanguageModelPromptRole role,
                                          const std::string& text) {
  std::vector<AILanguageModelPromptContentPtr> contents;
  contents.push_back(AILanguageModelPromptContent::NewText(text));
  return AILanguageModelPrompt::New(role, std::move(contents), false);
}

AILanguageModelPromptPtr CreateImagePrompt(AILanguageModelPromptRole role) {
  SkBitmap bitmap;
  bitmap.allocN32Pixels(1, 1);
  bitmap.eraseARGB(255, 1, 2, 3);
  std::vector<AILanguageModelPromptContentPtr> contents;
  contents.push_back(AILanguageModelPromptContent::NewBitmap(bitmap));
  return AILanguageModelPrompt::New(role, std::move(contents), false);
}

AILanguageModelExpectedPtr CreateExpected(AILanguageModelPromptType type,
                                          const std::string& language) {
  std::vector<AILanguageCodePtr> languages;
  languages.push_back(AILanguageCode::New(language));
  return AILanguageModelExpected::New(type, std::move(languages));
}

}  // namespace

class EchoAILanguageModelOHOSTest : public RenderViewHostTestHarness {
 protected:
  void SetUp() override {
    RenderViewHostTestHarness::SetUp();
    auto web_contents = TestWebContents::Create(browser_context(), nullptr);
    delegate_ = std::make_unique<MockWebContentsDelegate>();
    web_contents->SetDelegate(delegate_.get());
    SetContents(std::move(web_contents));
  }

  void TearDown() override {
    delegate_.reset();
    RenderViewHostTestHarness::TearDown();
  }

  void DestroyModel(EchoAILanguageModelOHOS& model) {
    model.Destroy();
    task_environment()->RunUntilIdle();
  }

  void CallPrompt(
      EchoAILanguageModelOHOS& model,
      std::vector<AILanguageModelPromptPtr> prompts,
      on_device_model::mojom::ResponseConstraintPtr constraint,
      mojo::PendingRemote<blink::mojom::ModelStreamingResponder>
          pending_responder) {
    model.Prompt(std::move(prompts), std::move(constraint),
                 std::move(pending_responder));
    task_environment()->RunUntilIdle();
  }

  void CallAppend(
      EchoAILanguageModelOHOS& model,
      std::vector<AILanguageModelPromptPtr> prompts,
      mojo::PendingRemote<blink::mojom::ModelStreamingResponder>
          pending_responder) {
    model.Append(std::move(prompts), std::move(pending_responder));
    task_environment()->RunUntilIdle();
  }

  void CallFork(
      EchoAILanguageModelOHOS& model,
      mojo::PendingRemote<blink::mojom::AIManagerCreateLanguageModelClient>
          client) {
    model.Fork(std::move(client));
    task_environment()->RunUntilIdle();
  }

  void CallMeasureInputUsage(
      EchoAILanguageModelOHOS& model,
      std::vector<AILanguageModelPromptPtr> input,
      base::OnceCallback<void(std::optional<uint32_t>)> callback) {
    model.MeasureInputUsage(std::move(input), std::move(callback));
  }

  std::unique_ptr<MockWebContentsDelegate> delegate_;
};

TEST_F(EchoAILanguageModelOHOSTest, ConstructorWithSamplingParams) {
  bool callback_called = false;
  bool callback_result = false;
  auto sampling_params = AILanguageModelSamplingParams::New(1, 0.5f);

  EchoAILanguageModelOHOS model(
      web_contents(),
      base::BindOnce([](bool* called, bool* result, bool success) {
        *called = true;
        *result = success;
      }, &callback_called, &callback_result),
      std::move(sampling_params), base::flat_set<AILanguageModelPromptType>(),
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelPromptPtr>(), 0);

  EXPECT_TRUE(delegate_->on_create_ai_session_called_);
  EXPECT_TRUE(callback_called);
  EXPECT_TRUE(callback_result);
}

TEST_F(EchoAILanguageModelOHOSTest, ConstructorWithoutSamplingParams) {
  bool callback_called = false;
  bool callback_result = false;

  EchoAILanguageModelOHOS model(
      web_contents(),
      base::BindOnce([](bool* called, bool* result, bool success) {
        *called = true;
        *result = success;
      }, &callback_called, &callback_result),
      nullptr, base::flat_set<AILanguageModelPromptType>(),
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelPromptPtr>(), 0);

  EXPECT_TRUE(delegate_->on_create_ai_session_called_);
  EXPECT_TRUE(callback_called);
  EXPECT_TRUE(callback_result);
}

TEST_F(EchoAILanguageModelOHOSTest, ConstructorWithInitialPrompts) {
  bool callback_called = false;
  bool callback_result = false;

  std::vector<AILanguageModelPromptPtr> initial_prompts;
  initial_prompts.push_back(CreateTextPrompt(AILanguageModelPromptRole::kSystem,
                                             "You are a helpful assistant"));
  initial_prompts.push_back(
      CreateTextPrompt(AILanguageModelPromptRole::kUser, "Hello"));

  EchoAILanguageModelOHOS model(
      web_contents(),
      base::BindOnce([](bool* called, bool* result, bool success) {
        *called = true;
        *result = success;
      }, &callback_called, &callback_result),
      nullptr, base::flat_set<AILanguageModelPromptType>(),
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelExpectedPtr>(), std::move(initial_prompts), 0);

  EXPECT_TRUE(delegate_->on_create_ai_session_called_);
  EXPECT_TRUE(callback_called);
  EXPECT_TRUE(callback_result);
}

TEST_F(EchoAILanguageModelOHOSTest,
       ConstructorSerializesEveryRoleAndExpectedType) {
  std::vector<AILanguageModelPromptPtr> initial_prompts;
  initial_prompts.push_back(
      CreateTextPrompt(AILanguageModelPromptRole::kSystem, "system"));
  initial_prompts.push_back(
      CreateTextPrompt(AILanguageModelPromptRole::kUser, "user"));
  initial_prompts.push_back(
      CreateTextPrompt(AILanguageModelPromptRole::kAssistant, "assistant"));
  initial_prompts.push_back(
      CreateTextPrompt(AILanguageModelPromptRole::kToolCall, "call"));
  initial_prompts.push_back(
      CreateTextPrompt(AILanguageModelPromptRole::kToolResponse, "response"));
  std::vector<AILanguageModelExpectedPtr> expected_inputs;
  expected_inputs.push_back(
      CreateExpected(AILanguageModelPromptType::kText, "en"));
  expected_inputs.push_back(
      CreateExpected(AILanguageModelPromptType::kImage, "en"));
  expected_inputs.push_back(
      CreateExpected(AILanguageModelPromptType::kAudio, "en"));
  expected_inputs.push_back(
      CreateExpected(AILanguageModelPromptType::kToolCall, "en"));
  expected_inputs.push_back(
      CreateExpected(AILanguageModelPromptType::kToolResponse, "en"));

  EchoAILanguageModelOHOS model(
      web_contents(), base::BindOnce([](bool) {}), nullptr,
      base::flat_set<AILanguageModelPromptType>(), std::move(expected_inputs),
      std::vector<AILanguageModelExpectedPtr>(), std::move(initial_prompts), 0);

  std::optional<base::Value> value =
      base::JSONReader::Read(delegate_->input_, base::JSON_PARSE_RFC);
  ASSERT_TRUE(value.has_value());
  ASSERT_TRUE(value->is_dict());
  const base::Value::List* prompts =
      value->GetDict().FindList("initialPrompts");
  ASSERT_NE(prompts, nullptr);
  ASSERT_EQ(prompts->size(), 5u);
  EXPECT_EQ(*(*prompts)[0].GetDict().FindString("role"), "system");
  EXPECT_EQ(*(*prompts)[1].GetDict().FindString("role"), "user");
  EXPECT_EQ(*(*prompts)[2].GetDict().FindString("role"), "assistant");
  EXPECT_EQ(*(*prompts)[3].GetDict().FindString("role"), "tool-call");
  EXPECT_EQ(*(*prompts)[4].GetDict().FindString("role"), "tool-response");
  const base::Value::List* expected =
      value->GetDict().FindList("expectedInputs");
  ASSERT_NE(expected, nullptr);
  ASSERT_EQ(expected->size(), 5u);
  EXPECT_EQ(*(*expected)[0].GetDict().FindString("type"), "text");
  EXPECT_EQ(*(*expected)[1].GetDict().FindString("type"), "image");
  EXPECT_EQ(*(*expected)[2].GetDict().FindString("type"), "audio");
  EXPECT_EQ(*(*expected)[3].GetDict().FindString("type"), "tool-call");
  EXPECT_EQ(*(*expected)[4].GetDict().FindString("type"), "tool-response");
}

TEST_F(EchoAILanguageModelOHOSTest,
       ConstructorSerializesBitmapsAndRemovesTemporaryFiles) {
  base::ScopedPathOverride temp_dir_override(base::DIR_TEMP);
  base::FilePath first_path;
  base::FilePath second_path;
  base::FilePath image_directory;
  {
    SkBitmap bitmap;
    bitmap.allocN32Pixels(1, 1);
    bitmap.eraseARGB(255, 1, 2, 3);
    std::vector<AILanguageModelPromptContentPtr> contents;
    contents.push_back(AILanguageModelPromptContent::NewBitmap(bitmap));
    contents.push_back(AILanguageModelPromptContent::NewBitmap(bitmap));
    std::vector<AILanguageModelPromptPtr> initial_prompts;
    initial_prompts.push_back(AILanguageModelPrompt::New(
        AILanguageModelPromptRole::kUser, std::move(contents), false));

    EchoAILanguageModelOHOS model(web_contents(), base::BindOnce([](bool) {}),
                                  nullptr,
                                  base::flat_set<AILanguageModelPromptType>(),
                                  std::vector<AILanguageModelExpectedPtr>(),
                                  std::vector<AILanguageModelExpectedPtr>(),
                                  std::move(initial_prompts), 0);

    std::optional<base::Value> value =
        base::JSONReader::Read(delegate_->input_, base::JSON_PARSE_RFC);
    ASSERT_TRUE(value.has_value());
    const base::Value::List* prompts =
        value->GetDict().FindList("initialPrompts");
    ASSERT_NE(prompts, nullptr);
    ASSERT_EQ(prompts->size(), 1u);
    const base::Value::List* serialized_contents =
        (*prompts)[0].GetDict().FindList("content");
    ASSERT_NE(serialized_contents, nullptr);
    ASSERT_EQ(serialized_contents->size(), 2u);
    EXPECT_EQ(*(*serialized_contents)[0].GetDict().FindString("type"), "image");
    EXPECT_EQ(*(*serialized_contents)[1].GetDict().FindString("type"), "image");
    const std::string* first_value =
        (*serialized_contents)[0].GetDict().FindString("value");
    const std::string* second_value =
        (*serialized_contents)[1].GetDict().FindString("value");
    ASSERT_NE(first_value, nullptr);
    ASSERT_NE(second_value, nullptr);
    first_path = base::FilePath(*first_value);
    second_path = base::FilePath(*second_value);
    image_directory = first_path.DirName();
    EXPECT_FALSE(first_path.empty());
    EXPECT_NE(first_path, second_path);
    EXPECT_EQ(image_directory, second_path.DirName());
    EXPECT_TRUE(base::PathExists(first_path));
    EXPECT_TRUE(base::PathExists(second_path));
  }

  EXPECT_FALSE(base::PathExists(first_path));
  EXPECT_FALSE(base::PathExists(second_path));
  EXPECT_FALSE(base::DirectoryExists(image_directory));
}

TEST_F(EchoAILanguageModelOHOSTest, ConstructorOmitsExpectedWithoutLanguages) {
  std::vector<AILanguageModelExpectedPtr> expected_outputs;
  expected_outputs.push_back(AILanguageModelExpected::New(
      AILanguageModelPromptType::kText, std::nullopt));

  EchoAILanguageModelOHOS model(
      web_contents(), base::BindOnce([](bool) {}), nullptr,
      base::flat_set<AILanguageModelPromptType>(),
      std::vector<AILanguageModelExpectedPtr>(), std::move(expected_outputs),
      std::vector<AILanguageModelPromptPtr>(), 0);

  std::optional<base::Value> value =
      base::JSONReader::Read(delegate_->input_, base::JSON_PARSE_RFC);
  ASSERT_TRUE(value.has_value());
  const base::Value::List* expected =
      value->GetDict().FindList("expectedOutputs");
  ASSERT_NE(expected, nullptr);
  EXPECT_TRUE(expected->empty());
}

TEST_F(EchoAILanguageModelOHOSTest, ConstructorWithoutDelegate) {
  web_contents()->SetDelegate(nullptr);
  bool callback_called = false;
  bool callback_result = false;

  EchoAILanguageModelOHOS model(
      web_contents(),
      base::BindOnce([](bool* called, bool* result, bool success) {
        *called = true;
        *result = success;
      }, &callback_called, &callback_result),
      nullptr, base::flat_set<AILanguageModelPromptType>(),
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelPromptPtr>(), 0);

  EXPECT_TRUE(callback_called);
  EXPECT_FALSE(callback_result);
}

TEST_F(EchoAILanguageModelOHOSTest, Prompt) {
  bool callback_called = false;
  bool callback_result = false;

  EchoAILanguageModelOHOS model(
      web_contents(),
      base::BindOnce([](bool* called, bool* result, bool success) {
        *called = true;
        *result = success;
      }, &callback_called, &callback_result),
      nullptr,
      base::flat_set<AILanguageModelPromptType>{
          AILanguageModelPromptType::kText},
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelPromptPtr>(), 0);

  std::vector<AILanguageModelPromptPtr> prompts;
  prompts.push_back(
      CreateTextPrompt(AILanguageModelPromptRole::kUser, "Hello"));

  MockModelStreamingResponder responder;
  CallPrompt(model, std::move(prompts), nullptr, responder.BindRemote());

  EXPECT_TRUE(delegate_->on_execute_ai_action_called_);
  EXPECT_EQ(delegate_->execute_type_, AISessionType::PROMPT);
}

TEST_F(EchoAILanguageModelOHOSTest, PromptWithHistory) {
  bool callback_called = false;
  bool callback_result = false;

  std::vector<AILanguageModelPromptPtr> initial_prompts;
  initial_prompts.push_back(CreateTextPrompt(AILanguageModelPromptRole::kSystem,
                                             "You are a helpful assistant"));

  EchoAILanguageModelOHOS model(
      web_contents(),
      base::BindOnce([](bool* called, bool* result, bool success) {
        *called = true;
        *result = success;
      }, &callback_called, &callback_result),
      nullptr,
      base::flat_set<AILanguageModelPromptType>{
          AILanguageModelPromptType::kText},
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelExpectedPtr>(), std::move(initial_prompts), 0);

  std::vector<AILanguageModelPromptPtr> prompts;
  prompts.push_back(
      CreateTextPrompt(AILanguageModelPromptRole::kUser, "Hello"));

  MockModelStreamingResponder responder;
  CallPrompt(model, std::move(prompts), nullptr, responder.BindRemote());

  EXPECT_TRUE(delegate_->on_execute_ai_action_called_);
}

TEST_F(EchoAILanguageModelOHOSTest, PromptAfterDestroy) {
  bool callback_called = false;
  bool callback_result = false;

  EchoAILanguageModelOHOS model(
      web_contents(),
      base::BindOnce([](bool* called, bool* result, bool success) {
        *called = true;
        *result = success;
      }, &callback_called, &callback_result),
      nullptr, base::flat_set<AILanguageModelPromptType>(),
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelPromptPtr>(), 0);

  DestroyModel(model);

  std::vector<AILanguageModelPromptPtr> prompts;
  prompts.push_back(
      CreateTextPrompt(AILanguageModelPromptRole::kUser, "Hello"));

  MockModelStreamingResponder responder;
  CallPrompt(model, std::move(prompts), nullptr, responder.BindRemote());

  EXPECT_TRUE(responder.on_error_called_);
  EXPECT_EQ(responder.error_status_,
            blink::mojom::ModelStreamingResponseStatus::kErrorSessionDestroyed);
}

TEST_F(EchoAILanguageModelOHOSTest, Append) {
  bool callback_called = false;
  bool callback_result = false;

  EchoAILanguageModelOHOS model(
      web_contents(),
      base::BindOnce([](bool* called, bool* result, bool success) {
        *called = true;
        *result = success;
      }, &callback_called, &callback_result),
      nullptr, base::flat_set<AILanguageModelPromptType>(),
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelPromptPtr>(), 100);

  std::vector<AILanguageModelPromptPtr> prompts;
  prompts.push_back(
      CreateTextPrompt(AILanguageModelPromptRole::kUser, "Hello"));

  MockModelStreamingResponder responder;
  CallAppend(model, std::move(prompts), responder.BindRemote());

  EXPECT_FALSE(responder.on_completion_called_);
  EXPECT_FALSE(responder.context_info_);
}

TEST_F(EchoAILanguageModelOHOSTest, Fork) {
  bool callback_called = false;
  bool callback_result = false;

  EchoAILanguageModelOHOS model(
      web_contents(),
      base::BindOnce([](bool* called, bool* result, bool success) {
        *called = true;
        *result = success;
      }, &callback_called, &callback_result),
      AILanguageModelSamplingParams::New(1, 0.5f),
      base::flat_set<AILanguageModelPromptType>(),
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelPromptPtr>(), 50);

  MockAIManagerCreateLanguageModelClient client;
  CallFork(model, client.BindRemote());

  EXPECT_TRUE(client.on_result_called_);
  EXPECT_TRUE(client.info_);
}

TEST_F(EchoAILanguageModelOHOSTest, Destroy) {
  bool callback_called = false;
  bool callback_result = false;

  EchoAILanguageModelOHOS model(
      web_contents(),
      base::BindOnce([](bool* called, bool* result, bool success) {
        *called = true;
        *result = success;
      }, &callback_called, &callback_result),
      nullptr,
      base::flat_set<AILanguageModelPromptType>{
          AILanguageModelPromptType::kText},
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelPromptPtr>(), 0);

  MockModelStreamingResponder responder1;
  std::vector<AILanguageModelPromptPtr> test;
  test.push_back(
      CreateTextPrompt(AILanguageModelPromptRole::kUser, "test"));
  CallPrompt(model, std::move(test),
      nullptr, responder1.BindRemote());

  MockModelStreamingResponder responder2;
  std::vector<AILanguageModelPromptPtr> test2;
  test2.push_back(
      CreateTextPrompt(AILanguageModelPromptRole::kUser, "test2"));
  CallPrompt(model, std::move(test2),
      nullptr, responder2.BindRemote());

  DestroyModel(model);

  EXPECT_TRUE(responder1.on_error_called_);
  EXPECT_TRUE(responder2.on_error_called_);
  EXPECT_EQ(responder1.error_status_,
            blink::mojom::ModelStreamingResponseStatus::kErrorSessionDestroyed);
  EXPECT_EQ(responder2.error_status_,
            blink::mojom::ModelStreamingResponseStatus::kErrorSessionDestroyed);
}

TEST_F(EchoAILanguageModelOHOSTest, MeasureInputUsage) {
  bool callback_called = false;
  bool callback_result = false;

  EchoAILanguageModelOHOS model(
      web_contents(),
      base::BindOnce([](bool* called, bool* result, bool success) {
        *called = true;
        *result = success;
      }, &callback_called, &callback_result),
      nullptr, base::flat_set<AILanguageModelPromptType>(),
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelPromptPtr>(), 0);

  std::vector<AILanguageModelPromptPtr> input;
  input.push_back(
      CreateTextPrompt(AILanguageModelPromptRole::kUser, "Hello World"));

  uint32_t measured_usage = 0;
  CallMeasureInputUsage(
      model, std::move(input),
      base::BindOnce(
          [](uint32_t* output, std::optional<uint32_t> usage) {
            *output = usage.value_or(0);
          },
          &measured_usage));

  EXPECT_EQ(measured_usage, 11u);
}

TEST_F(EchoAILanguageModelOHOSTest,
       MeasureInputUsageCountsNonTextAsEstimatedHundred) {
  EchoAILanguageModelOHOS model(web_contents(), base::BindOnce([](bool) {}),
                                nullptr,
                                base::flat_set<AILanguageModelPromptType>(),
                                std::vector<AILanguageModelExpectedPtr>(),
                                std::vector<AILanguageModelExpectedPtr>(),
                                std::vector<AILanguageModelPromptPtr>(), 0);

  std::vector<AILanguageModelPromptPtr> input;
  input.push_back(CreateTextPrompt(AILanguageModelPromptRole::kUser, "abc"));
  input.push_back(CreateImagePrompt(AILanguageModelPromptRole::kUser));

  uint32_t measured_usage = 0;
  CallMeasureInputUsage(
      model, std::move(input),
      base::BindOnce(
          [](uint32_t* output, std::optional<uint32_t> usage) {
            *output = usage.value_or(0);
          },
          &measured_usage));

  EXPECT_EQ(measured_usage, 103u);
}

TEST_F(EchoAILanguageModelOHOSTest, Prompt_UnsupportedInputType_GenericFailure) {
  EchoAILanguageModelOHOS model(
      web_contents(), base::BindOnce([](bool) {}), nullptr,
      base::flat_set<AILanguageModelPromptType>{},
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelPromptPtr>(), 0);

  std::vector<AILanguageModelPromptPtr> prompts;
  prompts.push_back(CreateImagePrompt(AILanguageModelPromptRole::kUser));

  MockModelStreamingResponder responder;
  CallPrompt(model, std::move(prompts), nullptr, responder.BindRemote());

  EXPECT_TRUE(responder.on_error_called_);
  EXPECT_EQ(responder.error_status_,
            blink::mojom::ModelStreamingResponseStatus::kErrorGenericFailure);
  EXPECT_FALSE(delegate_->on_execute_ai_action_called_);
}

TEST_F(EchoAILanguageModelOHOSTest, Append_UnsupportedInputType_GenericFailure) {
  EchoAILanguageModelOHOS model(
      web_contents(), base::BindOnce([](bool) {}), nullptr,
      base::flat_set<AILanguageModelPromptType>{},
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelPromptPtr>(), 0);

  std::vector<AILanguageModelPromptPtr> prompts;
  prompts.push_back(CreateImagePrompt(AILanguageModelPromptRole::kUser));

  MockModelStreamingResponder responder;
  CallAppend(model, std::move(prompts), responder.BindRemote());

  EXPECT_TRUE(responder.on_error_called_);
  EXPECT_EQ(responder.error_status_,
            blink::mojom::ModelStreamingResponseStatus::kErrorGenericFailure);
}

TEST_F(EchoAILanguageModelOHOSTest, Prompt_InputTooLarge_QuotaErrorInfo) {
  EchoAILanguageModelOHOS model(
      web_contents(), base::BindOnce([](bool) {}), nullptr,
      base::flat_set<AILanguageModelPromptType>{
          AILanguageModelPromptType::kText},
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelPromptPtr>(),
      EchoAIManagerOHOS::kMaxContextSizeInTokens);

  std::vector<AILanguageModelPromptPtr> prompts;
  prompts.push_back(
      CreateTextPrompt(AILanguageModelPromptRole::kUser, "Hello"));

  MockModelStreamingResponder responder;
  CallPrompt(model, std::move(prompts), nullptr, responder.BindRemote());

  EXPECT_TRUE(responder.on_error_called_);
  EXPECT_EQ(responder.error_status_,
            blink::mojom::ModelStreamingResponseStatus::kErrorInputTooLarge);
}

TEST_F(EchoAILanguageModelOHOSTest, Append_InputTooLarge_QuotaErrorInfo) {
  EchoAILanguageModelOHOS model(
      web_contents(), base::BindOnce([](bool) {}), nullptr,
      base::flat_set<AILanguageModelPromptType>{
          AILanguageModelPromptType::kText},
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelPromptPtr>(),
      EchoAIManagerOHOS::kMaxContextSizeInTokens);

  std::vector<AILanguageModelPromptPtr> prompts;
  prompts.push_back(
      CreateTextPrompt(AILanguageModelPromptRole::kUser, "Hello"));

  MockModelStreamingResponder responder;
  CallAppend(model, std::move(prompts), responder.BindRemote());

  EXPECT_TRUE(responder.on_error_called_);
  EXPECT_EQ(responder.error_status_,
            blink::mojom::ModelStreamingResponseStatus::kErrorInputTooLarge);
}

TEST_F(EchoAILanguageModelOHOSTest, Prompt_ValidTextInput_ExecutesAction) {
  EchoAILanguageModelOHOS model(
      web_contents(), base::BindOnce([](bool) {}), nullptr,
      base::flat_set<AILanguageModelPromptType>{
          AILanguageModelPromptType::kText},
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelPromptPtr>(), 0);

  std::vector<AILanguageModelPromptPtr> prompts;
  prompts.push_back(
      CreateTextPrompt(AILanguageModelPromptRole::kUser, "Hello"));

  MockModelStreamingResponder responder;
  CallPrompt(model, std::move(prompts), nullptr, responder.BindRemote());

  EXPECT_FALSE(responder.on_error_called_);
  EXPECT_TRUE(delegate_->on_execute_ai_action_called_);
  EXPECT_EQ(delegate_->execute_type_, AISessionType::PROMPT);
}

TEST_F(EchoAILanguageModelOHOSTest, Prompt_AudioInput_ExecutesAction) {
  EchoAILanguageModelOHOS model(
      web_contents(), base::BindOnce([](bool) {}), nullptr,
      base::flat_set<AILanguageModelPromptType>{
          AILanguageModelPromptType::kAudio},
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelPromptPtr>(), 0);

  auto audio_data = on_device_model::mojom::AudioData::New(
      0,  // channel_count
      16000,
      1,  // frame_count
      std::vector<float>{0.0f});
  std::vector<AILanguageModelPromptContentPtr> contents;
  contents.push_back(AILanguageModelPromptContent::NewAudio(
      std::move(audio_data)));
  std::vector<AILanguageModelPromptPtr> prompts;
  prompts.push_back(AILanguageModelPrompt::New(
      AILanguageModelPromptRole::kUser, std::move(contents), false));

  MockModelStreamingResponder responder;
  CallPrompt(model, std::move(prompts), nullptr, responder.BindRemote());

  EXPECT_FALSE(responder.on_error_called_);
  EXPECT_TRUE(delegate_->on_execute_ai_action_called_);
}

TEST_F(EchoAILanguageModelOHOSTest, Append_ValidTextInput_Completes) {
  EchoAILanguageModelOHOS model(
      web_contents(), base::BindOnce([](bool) {}), nullptr,
      base::flat_set<AILanguageModelPromptType>{
          AILanguageModelPromptType::kText},
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelPromptPtr>(), 100);

  std::vector<AILanguageModelPromptPtr> prompts;
  prompts.push_back(
      CreateTextPrompt(AILanguageModelPromptRole::kUser, "Hello"));

  MockModelStreamingResponder responder;
  CallAppend(model, std::move(prompts), responder.BindRemote());

  EXPECT_FALSE(responder.on_error_called_);
  EXPECT_TRUE(responder.on_completion_called_);
}

TEST_F(EchoAILanguageModelOHOSTest, Prompt_AudioUnsupported_GenericFailure) {
  EchoAILanguageModelOHOS model(
      web_contents(), base::BindOnce([](bool) {}), nullptr,
      base::flat_set<AILanguageModelPromptType>{
          AILanguageModelPromptType::kText},
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelPromptPtr>(), 0);

  auto audio_data = on_device_model::mojom::AudioData::New(
      1, 16000, 1, std::vector<float>{0.0f});
  std::vector<AILanguageModelPromptContentPtr> contents;
  contents.push_back(AILanguageModelPromptContent::NewAudio(
      std::move(audio_data)));
  std::vector<AILanguageModelPromptPtr> prompts;
  prompts.push_back(AILanguageModelPrompt::New(
      AILanguageModelPromptRole::kUser, std::move(contents), false));

  MockModelStreamingResponder responder;
  CallPrompt(model, std::move(prompts), nullptr, responder.BindRemote());

  EXPECT_TRUE(responder.on_error_called_);
  EXPECT_EQ(responder.error_status_,
            blink::mojom::ModelStreamingResponseStatus::kErrorGenericFailure);
}

TEST_F(EchoAILanguageModelOHOSTest, Prompt_BitmapEncodeFailure_EmptyValue) {
  EchoAILanguageModelOHOS model(
      web_contents(), base::BindOnce([](bool) {}), nullptr,
      base::flat_set<AILanguageModelPromptType>{
          AILanguageModelPromptType::kImage},
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelPromptPtr>(), 0);

  SkBitmap empty_bitmap;
  std::vector<AILanguageModelPromptContentPtr> contents;
  contents.push_back(AILanguageModelPromptContent::NewBitmap(empty_bitmap));
  std::vector<AILanguageModelPromptPtr> prompts;
  prompts.push_back(AILanguageModelPrompt::New(
      AILanguageModelPromptRole::kUser, std::move(contents), false));

  MockModelStreamingResponder responder;
  CallPrompt(model, std::move(prompts), nullptr, responder.BindRemote());

  EXPECT_FALSE(responder.on_error_called_);
  EXPECT_TRUE(delegate_->on_execute_ai_action_called_);
}

TEST_F(EchoAILanguageModelOHOSTest, Prompt_MixedTextAndImage_AccumulatesTokens) {
  EchoAILanguageModelOHOS model(
      web_contents(), base::BindOnce([](bool) {}), nullptr,
      base::flat_set<AILanguageModelPromptType>{
          AILanguageModelPromptType::kText, AILanguageModelPromptType::kImage},
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelPromptPtr>(), 0);

  SkBitmap bitmap;
  bitmap.allocN32Pixels(1, 1);
  bitmap.eraseARGB(255, 1, 2, 3);
  std::vector<AILanguageModelPromptContentPtr> contents;
  contents.push_back(AILanguageModelPromptContent::NewText("Hello"));
  contents.push_back(AILanguageModelPromptContent::NewBitmap(bitmap));
  std::vector<AILanguageModelPromptPtr> prompts;
  prompts.push_back(AILanguageModelPrompt::New(
      AILanguageModelPromptRole::kUser, std::move(contents), false));

  MockModelStreamingResponder responder;
  CallPrompt(model, std::move(prompts), nullptr, responder.BindRemote());

  EXPECT_FALSE(responder.on_error_called_);
  EXPECT_TRUE(delegate_->on_execute_ai_action_called_);
}

TEST_F(EchoAILanguageModelOHOSTest, WriteAudioDataToFileExistingDirectory) {
  base::ScopedPathOverride temp_dir_override(base::DIR_TEMP);
  auto audio_data = on_device_model::mojom::AudioData::New(
      1, 16000, 1, std::vector<float>{0.0f});
  const std::string uuid = "echo_ai_language_model_existing_dir";

  // The first call creates the directory, the second call hits the
  // DirectoryExists() true branch.
  EXPECT_FALSE(WriteAudioDataToFile(audio_data, uuid).empty());
  EXPECT_FALSE(WriteAudioDataToFile(audio_data, uuid).empty());
}

TEST_F(EchoAILanguageModelOHOSTest, WriteAudioDataToFileInvalidParams) {
  auto audio_data = on_device_model::mojom::AudioData::New(
      0, 16000, 1, std::vector<float>{0.0f});
  EXPECT_TRUE(WriteAudioDataToFile(audio_data, "invalid_params").empty());
}

TEST_F(EchoAILanguageModelOHOSTest, WriteAudioDataToFileSampleRateTooHigh) {
  auto audio_data = on_device_model::mojom::AudioData::New(
      1, 1000000, 1, std::vector<float>{0.0f});
  EXPECT_TRUE(WriteAudioDataToFile(audio_data, "sample_rate_too_high").empty());
}

TEST_F(EchoAILanguageModelOHOSTest, WriteAudioDataToFileDataSizeMismatch) {
  auto audio_data = on_device_model::mojom::AudioData::New(
      1, 16000, 10, std::vector<float>{0.0f});
  EXPECT_TRUE(WriteAudioDataToFile(audio_data, "data_size_mismatch").empty());
}

TEST_F(EchoAILanguageModelOHOSTest, WriteAudioDataToFileFrameCountZero) {
  auto audio_data = on_device_model::mojom::AudioData::New(
      1, 16000, 0, std::vector<float>{0.0f});
  EXPECT_TRUE(WriteAudioDataToFile(audio_data, "frame_count_zero").empty());
}

TEST_F(EchoAILanguageModelOHOSTest, WriteAudioDataToFileSampleRateZero) {
  auto audio_data = on_device_model::mojom::AudioData::New(
      1, 0, 1, std::vector<float>{0.0f});
  EXPECT_TRUE(WriteAudioDataToFile(audio_data, "sample_rate_zero").empty());
}

TEST_F(EchoAILanguageModelOHOSTest, WriteAudioDataToFileChannelCountNegative) {
  auto audio_data = on_device_model::mojom::AudioData::New(
      -1, 16000, 1, std::vector<float>{0.0f});
  EXPECT_TRUE(WriteAudioDataToFile(audio_data, "channel_count_negative").empty());
}

TEST_F(EchoAILanguageModelOHOSTest, ForkWithPromptsAndExpectedCopies) {
  std::vector<AILanguageModelPromptPtr> initial_prompts;
  initial_prompts.push_back(
      CreateTextPrompt(AILanguageModelPromptRole::kSystem, "system"));
  std::vector<AILanguageModelExpectedPtr> expected_inputs;
  expected_inputs.push_back(
      CreateExpected(AILanguageModelPromptType::kText, "en"));
  std::vector<AILanguageModelExpectedPtr> expected_outputs;
  expected_outputs.push_back(
      CreateExpected(AILanguageModelPromptType::kText, "en"));

  EchoAILanguageModelOHOS model(
      web_contents(), base::BindOnce([](bool) {}),
      AILanguageModelSamplingParams::New(1, 0.5f),
      base::flat_set<AILanguageModelPromptType>{
          AILanguageModelPromptType::kText},
      std::move(expected_inputs), std::move(expected_outputs),
      std::move(initial_prompts), 0);

  std::vector<AILanguageModelPromptPtr> prompts;
  prompts.push_back(
      CreateTextPrompt(AILanguageModelPromptRole::kUser, "hello"));
  MockModelStreamingResponder responder;
  CallPrompt(model, std::move(prompts), nullptr, responder.BindRemote());

  MockAIManagerCreateLanguageModelClient client;
  CallFork(model, client.BindRemote());

  EXPECT_TRUE(client.on_result_called_);
  EXPECT_TRUE(client.info_);
}

TEST_F(EchoAILanguageModelOHOSTest, Fork_DelegateCreateSessionFails) {
  EchoAILanguageModelOHOS model(
      web_contents(), base::BindOnce([](bool) {}), nullptr,
      base::flat_set<AILanguageModelPromptType>{
          AILanguageModelPromptType::kText},
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelExpectedPtr>(),
      std::vector<AILanguageModelPromptPtr>(), 0);

  delegate_->SetCreateSessionResult(AISessionResultType::FAILURE);
  MockAIManagerCreateLanguageModelClient client;
  CallFork(model, client.BindRemote());

  EXPECT_FALSE(client.on_result_called_);
  EXPECT_TRUE(client.on_error_called_);
  EXPECT_EQ(client.error_,
            blink::mojom::AIManagerCreateClientError::kUnableToCreateSession);
}

}  // namespace content
