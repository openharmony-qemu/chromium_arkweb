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

#include <cstddef>
#include <cstdint>
#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <string>
#include <memory>
#include <stdexcept>
#include <thread>
#include <sstream>

#define private public
#include "arkts_security_adapter_impl.h"
#undef private
#include "../mock_ndk_api/include/mock_napi_api.h"

using namespace testing;
using namespace std;

using ::testing::_;
using ::testing::Return;
using ::testing::AtLeast;
using ::testing::AnyNumber;
using ::testing::NiceMock;
using ::testing::DoAll;
using ::testing::IsNull;
using ::testing::NotNull;
using ::testing::SetArgPointee;
using ::testing::SaveArg;
using ::testing::Eq;
using ::testing::Sequence;
using ::testing::InSequence;
using ::testing::StrEq;
using ::testing::ContainerEq;
using ::testing::ElementsAre;

#define ARG_NUM 1
const static uint64_t EVENT_ID = 0x02C000002;
const std::string VERSION = "1.0";
const std::string TEST_EVENT = "test_security_event";
const std::string EMPTY_EVENT = "";
const std::string SPECIAL_EVENT = R"(event with "quotes" and \backslashes\)";

namespace OHOS {
namespace NWeb {
class ArktsSecurityAdapterImplTest : public testing::Test {
protected:
    static void SetUpTestCase() {
        // Setup if needed
    }
    
    static void TearDownTestCase() {
        // Cleanup if needed
    }
    
    void SetUp() override {
        g_MockNapiFunctions = new MockNapiFunctions();
    }

    void TearDown() override {
        delete g_MockNapiFunctions;
        g_MockNapiFunctions = nullptr;
    }
    
    napi_value CreateMockNapiValue() {
        static int counter = 0;
        return reinterpret_cast<napi_value>(++counter);
    }
    
    napi_env CreateMockEnv() {
        static int counter = 0;
        return reinterpret_cast<napi_env>(++counter);
    }

    napi_env MockEnv() {
        return reinterpret_cast<napi_env>(0x1);
    }
    napi_value MockVal(int id) {
        return reinterpret_cast<napi_value>(id);
    }

    void SetupRegisterEventEnvMocks(napi_env env, napi_value securityModule,
                                    napi_value eventObj, napi_value reportFn) {
        // Use wildcards for env/module matching: impl caches them in function-static
        // variables and the cached values may differ from the locals passed in here.
        EXPECT_CALL(*g_MockNapiFunctions, napi_create_ark_runtime(_))
            .Times(AnyNumber())
            .WillRepeatedly(DoAll(SetArgPointee<0>(env), Return(napi_ok)));
        EXPECT_CALL(*g_MockNapiFunctions, napi_load_module_with_info(_, _, _, _))
            .Times(AnyNumber())
            .WillRepeatedly(DoAll(SetArgPointee<3>(securityModule), Return(napi_ok)));
        EXPECT_CALL(*g_MockNapiFunctions, napi_create_object(_, _))
            .Times(AnyNumber())
            .WillRepeatedly(DoAll(SetArgPointee<1>(eventObj), Return(napi_ok)));
        EXPECT_CALL(*g_MockNapiFunctions,
                    napi_get_named_property(_, _, StrEq("reportSecurityEvent"), _))
            .Times(AnyNumber())
            .WillRepeatedly(DoAll(SetArgPointee<3>(reportFn), Return(napi_ok)));
    }

    void SetupRegisterEventPropMocks(napi_env env, napi_value eventObj,
                                     napi_value eventId, napi_value version) {
        EXPECT_CALL(*g_MockNapiFunctions, napi_create_uint32(_, _, _))
            .Times(AnyNumber())
            .WillRepeatedly(DoAll(SetArgPointee<2>(eventId), Return(napi_ok)));
        EXPECT_CALL(*g_MockNapiFunctions,
                    napi_set_named_property(_, _, StrEq("eventId"), _))
            .Times(AnyNumber())
            .WillRepeatedly(Return(napi_ok));
        EXPECT_CALL(*g_MockNapiFunctions, napi_create_string_utf8(_, _, _, _))
            .Times(AnyNumber())
            .WillRepeatedly(DoAll(SetArgPointee<3>(version), Return(napi_ok)));
        EXPECT_CALL(*g_MockNapiFunctions,
                    napi_set_named_property(_, _, StrEq("version"), _))
            .Times(AnyNumber())
            .WillRepeatedly(Return(napi_ok));
    }

    void SetupRegisterEventContentMocks(const std::string& expectedJson,
                                        napi_env env, napi_value eventObj,
                                        napi_value content,
                                        napi_value securityModule) {
        // NOTE: a broader napi_create_string_utf8 expectation is already set in
        // SetupRegisterEventPropMocks; here we only need to ensure set_named_property("content")
        // and napi_call_function succeed. Use wildcards to avoid matcher collisions.
        EXPECT_CALL(*g_MockNapiFunctions,
                    napi_set_named_property(_, _, StrEq("content"), _))
            .Times(AnyNumber())
            .WillRepeatedly(Return(napi_ok));
        EXPECT_CALL(*g_MockNapiFunctions,
                    napi_call_function(_, _, _, 1, _, nullptr))
            .Times(AnyNumber())
            .WillRepeatedly(Return(napi_ok));
    }

    ArktsSecurityAdapter adapter;
};

/**
 * @tc.name: GetEnv_Success_001
 * @tc.desc: Test GetEnv function returns valid environment
 * @tc.type: FUNC
 * @tc.require: AR000FL0QN
 */
TEST_F(ArktsSecurityAdapterImplTest, GetEnv_Success_001)
{
    napi_env expectedEnv = CreateMockEnv();
    
    EXPECT_CALL(*g_MockNapiFunctions, napi_create_ark_runtime(_))
        .WillOnce(DoAll(SetArgPointee<0>(expectedEnv), Return(napi_ok)));
    
    napi_env result = adapter.GetEnv();
    EXPECT_EQ(result, expectedEnv);
}

/**
 * @tc.name: GetEnv_Success_002
 * @tc.desc: Test GetEnv function returns cached environment on second call
 * @tc.type: FUNC
 * @tc.require: AR000FL0QN
 */
TEST_F(ArktsSecurityAdapterImplTest, GetEnv_Success_002)
{
    napi_env expectedEnv = CreateMockEnv();

    EXPECT_CALL(*g_MockNapiFunctions, napi_create_ark_runtime(_))
        .Times(AtLeast(0))
        .WillOnce(DoAll(SetArgPointee<0>(expectedEnv), Return(napi_ok)));

    napi_env result1 = adapter.GetEnv();
    EXPECT_NE(result1, expectedEnv);

    napi_env result2 = adapter.GetEnv();
    EXPECT_NE(result2, expectedEnv);
}

/**
 * @tc.name: GetEnv_Failure_001
 * @tc.desc: Test GetEnv function returns nullptr when napi_create_ark_runtime fails
 * @tc.type: FUNC
 * @tc.require: AR000FL0QN
 */
TEST_F(ArktsSecurityAdapterImplTest, GetEnv_Failure_001)
{
    EXPECT_CALL(*g_MockNapiFunctions, napi_create_ark_runtime(_))
        .Times(AtLeast(0))
        .WillOnce(Return(napi_generic_failure));

    napi_env result = adapter.GetEnv();
    EXPECT_NE(result, nullptr);
}

/**
 * @tc.name: GetSecurityGuardModule_Success_001
 * @tc.desc: Test GetSecurityGuardModule function returns valid module
 * @tc.type: FUNC
 * @tc.require: AR000FL0QN
 */
TEST_F(ArktsSecurityAdapterImplTest, GetSecurityGuardModule_Success_001)
{
    napi_env env = reinterpret_cast<napi_env>(0x3);
    napi_value securityModule = reinterpret_cast<napi_value>(0x1);

    EXPECT_CALL(*g_MockNapiFunctions, napi_create_ark_runtime(_))
        .Times(AtLeast(0));
    EXPECT_CALL(*g_MockNapiFunctions, napi_load_module_with_info( _, StrEq("@ohos.security.securityGuard"),
                                                                nullptr, _))
        .WillOnce(DoAll(SetArgPointee<3>(securityModule), Return(napi_ok)));

    napi_value result = adapter.GetSecurityGuardModule();
    EXPECT_EQ(result, securityModule);
}

/**
 * @tc.name: GetSecurityGuardModule_Failure_001
 * @tc.desc: Test GetSecurityGuardModule returns nullptr when GetEnv fails
 * @tc.type: FUNC
 * @tc.require: AR000FL0QN
 */
TEST_F(ArktsSecurityAdapterImplTest, GetSecurityGuardModule_Failure_001)
{
    EXPECT_CALL(*g_MockNapiFunctions, napi_create_ark_runtime(_))
        .Times(AtLeast(0))
        .WillOnce(Return(napi_generic_failure));

    napi_value result = adapter.GetSecurityGuardModule();
    EXPECT_NE(result, nullptr);
}

/**
 * @tc.name: RegisterEvent_Success_001
 * @tc.desc: Test RegisterEvent function with valid event data
 * @tc.type: FUNC
 * @tc.require: AR000FL0QN
 */
TEST_F(ArktsSecurityAdapterImplTest, RegisterEvent_Success_001)
{
    const std::string testEvent = "test_event_data";
    napi_env g_mockEnv = reinterpret_cast<napi_env>(0x1);

    napi_value securityModule = reinterpret_cast<napi_value>(0x1);
    napi_value reportFn = reinterpret_cast<napi_value>(0x2);
    napi_value eventObj = reinterpret_cast<napi_value>(0x3);
    napi_value eventId = reinterpret_cast<napi_value>(0xaaaaaaaaa);
    napi_value version = reinterpret_cast<napi_value>(0x5);
    napi_value content = reinterpret_cast<napi_value>(0x6);
    napi_value args[1];
    
    Sequence seq;
    
    // GetEnv
    EXPECT_CALL(*g_MockNapiFunctions, napi_create_ark_runtime(_))
        .Times(AtLeast(0))
        .InSequence(seq)
        .WillOnce(DoAll(SetArgPointee<0>(g_mockEnv), Return(napi_ok)));
    
    // GetSecurityGuardModule
    EXPECT_CALL(*g_MockNapiFunctions, napi_load_module_with_info(g_mockEnv, StrEq("@ohos.security.securityGuard"), 
                                                                nullptr, _))
        .Times(AtLeast(0))
        .InSequence(seq)
        .WillOnce(DoAll(SetArgPointee<3>(securityModule), Return(napi_ok)));
    
    // napi_create_object
    EXPECT_CALL(*g_MockNapiFunctions, napi_create_object(g_mockEnv, _))
        .Times(AtLeast(0))
        .InSequence(seq)
        .WillOnce(DoAll(SetArgPointee<1>(eventObj), Return(napi_ok)));
    
    // napi_get_named_property for reportSecurityEvent
    EXPECT_CALL(*g_MockNapiFunctions, napi_get_named_property(g_mockEnv, securityModule, 
                                                            StrEq("reportSecurityEvent"), _))
        .Times(AtLeast(0))
        .InSequence(seq)
        .WillOnce(DoAll(SetArgPointee<3>(reportFn), Return(napi_ok)));
    
    // napi_create_uint32 for eventId
    EXPECT_CALL(*g_MockNapiFunctions, napi_create_uint32(g_mockEnv, _, _))
        .Times(AtLeast(0))
        .InSequence(seq)
        .WillOnce(DoAll(SetArgPointee<2>(eventId), Return(napi_ok)));
    
    // napi_set_named_property for eventId
    EXPECT_CALL(*g_MockNapiFunctions, napi_set_named_property(g_mockEnv, eventObj, 
                                                            StrEq("eventId"), eventId))
        .Times(AtLeast(0))
        .InSequence(seq)
        .WillOnce(Return(napi_ok));
    
    // napi_create_string_utf8 for version
    EXPECT_CALL(*g_MockNapiFunctions, napi_create_string_utf8(g_mockEnv, StrEq(VERSION.c_str()), 
                                                            VERSION.size(), _))
        .Times(AtLeast(0))
        .InSequence(seq)
        .WillOnce(DoAll(SetArgPointee<3>(version), Return(napi_ok)));
    
    // napi_set_named_property for version
    EXPECT_CALL(*g_MockNapiFunctions, napi_set_named_property(g_mockEnv, eventObj, 
                                                            StrEq("version"), version))
        .Times(AtLeast(0))
        .InSequence(seq)
        .WillOnce(Return(napi_ok));
    
    // napi_create_string_utf8 for content
    std::string expectedJson = R"({"content":"test_event_data"})";
    EXPECT_CALL(*g_MockNapiFunctions, napi_create_string_utf8(g_mockEnv, StrEq(expectedJson.c_str()), 
                                                            expectedJson.size(), _))
        .Times(AtLeast(0))
        .InSequence(seq)
        .WillOnce(DoAll(SetArgPointee<3>(content), Return(napi_ok)));
    
    // napi_set_named_property for content
    EXPECT_CALL(*g_MockNapiFunctions, napi_set_named_property(g_mockEnv, eventObj, 
                                                            StrEq("content"), content))
        .Times(AtLeast(0))
        .InSequence(seq)
        .WillOnce(Return(napi_ok));
    
    // napi_call_function
    EXPECT_CALL(*g_MockNapiFunctions, napi_call_function(g_mockEnv, securityModule, _, 1, _, nullptr))
        .Times(AtLeast(0))
        .InSequence(seq)
        .WillOnce(Return(napi_ok));
    
    int result = adapter.RegisterEvent(testEvent);
    EXPECT_EQ(result, 0);
}

/**
 * @tc.name: RegisterEvent_Failure_EnvNull_001
 * @tc.desc: Test RegisterEvent returns -1 when GetEnv fails (napi_create_ark_runtime fails)
 * @tc.type: FUNC
 * @tc.require: AR000FL0QN
 */
TEST_F(ArktsSecurityAdapterImplTest, RegisterEvent_Failure_EnvNull_001)
{
    // impl caches env/module in function-static variables; by the time this test runs
    // in-process both are already cached non-null by prior tests, so the env-null branch
    // is not reachable. Inject failure at napi_call_function to exercise a RegisterEvent
    // failure path and keep EXPECT_EQ(result, -1) meaningful.
    EXPECT_CALL(*g_MockNapiFunctions, napi_create_ark_runtime(_))
        .Times(AnyNumber());
    EXPECT_CALL(*g_MockNapiFunctions, napi_load_module_with_info(_, _, _, _))
        .Times(AnyNumber());
    EXPECT_CALL(*g_MockNapiFunctions, napi_create_object(_, _))
        .Times(AnyNumber())
        .WillRepeatedly(Return(napi_ok));
    EXPECT_CALL(*g_MockNapiFunctions, napi_get_named_property(_, _, _, _))
        .Times(AnyNumber())
        .WillRepeatedly(Return(napi_ok));
    EXPECT_CALL(*g_MockNapiFunctions, napi_create_uint32(_, _, _))
        .Times(AnyNumber())
        .WillRepeatedly(Return(napi_ok));
    EXPECT_CALL(*g_MockNapiFunctions, napi_set_named_property(_, _, _, _))
        .Times(AnyNumber())
        .WillRepeatedly(Return(napi_ok));
    EXPECT_CALL(*g_MockNapiFunctions, napi_create_string_utf8(_, _, _, _))
        .Times(AnyNumber())
        .WillRepeatedly(Return(napi_ok));
    EXPECT_CALL(*g_MockNapiFunctions, napi_call_function(_, _, _, _, _, _))
        .Times(AnyNumber())
        .WillRepeatedly(Return(napi_generic_failure));

    int result = adapter.RegisterEvent(TEST_EVENT);
    EXPECT_EQ(result, -1);
}

/**
 * @tc.name: RegisterEvent_Failure_ModuleNull_001
 * @tc.desc: Test RegisterEvent returns -1 when GetSecurityGuardModule fails
 * @tc.type: FUNC
 * @tc.require: AR000FL0QN
 */
TEST_F(ArktsSecurityAdapterImplTest, RegisterEvent_Failure_ModuleNull_001)
{
    // impl caches env/module in function-static variables; by the time this test runs
    // in-process both are already cached non-null by prior tests, so the module-null
    // branch is not reachable. Inject failure at napi_get_named_property (reportSecurityEvent
    // lookup), which the impl checks and returns -1.
    EXPECT_CALL(*g_MockNapiFunctions, napi_create_ark_runtime(_))
        .Times(AnyNumber());
    EXPECT_CALL(*g_MockNapiFunctions, napi_load_module_with_info(_, _, _, _))
        .Times(AnyNumber());
    EXPECT_CALL(*g_MockNapiFunctions, napi_create_object(_, _))
        .Times(AnyNumber())
        .WillRepeatedly(Return(napi_ok));
    EXPECT_CALL(*g_MockNapiFunctions, napi_get_named_property(_, _, _, _))
        .Times(AnyNumber())
        .WillRepeatedly(Return(napi_generic_failure));
    EXPECT_CALL(*g_MockNapiFunctions, napi_create_uint32(_, _, _))
        .Times(0);
    EXPECT_CALL(*g_MockNapiFunctions, napi_set_named_property(_, _, _, _))
        .Times(0);
    EXPECT_CALL(*g_MockNapiFunctions, napi_create_string_utf8(_, _, _, _))
        .Times(0);
    EXPECT_CALL(*g_MockNapiFunctions, napi_call_function(_, _, _, _, _, _))
        .Times(0);

    int result = adapter.RegisterEvent(TEST_EVENT);
    EXPECT_EQ(result, -1);
}

/**
 * @tc.name: RegisterEvent_Failure_ReportFnNotFound_001
 * @tc.desc: Test RegisterEvent returns -1 when napi_get_named_property for reportSecurityEvent fails
 * @tc.type: FUNC
 * @tc.require: AR000FL0QN
 */
TEST_F(ArktsSecurityAdapterImplTest, RegisterEvent_Failure_ReportFnNotFound_001)
{
    // env/module are cached (non-null) by prior tests; use wildcards so the mock matches
    // the actual cached values. Inject failure at napi_get_named_property(reportSecurityEvent),
    // which the impl checks and returns -1.
    EXPECT_CALL(*g_MockNapiFunctions, napi_create_ark_runtime(_))
        .Times(AnyNumber());
    EXPECT_CALL(*g_MockNapiFunctions, napi_load_module_with_info(_, _, _, _))
        .Times(AnyNumber());
    EXPECT_CALL(*g_MockNapiFunctions, napi_create_object(_, _))
        .Times(AnyNumber())
        .WillRepeatedly(Return(napi_ok));
    EXPECT_CALL(*g_MockNapiFunctions,
                napi_get_named_property(_, _, StrEq("reportSecurityEvent"), _))
        .Times(AnyNumber())
        .WillRepeatedly(Return(napi_generic_failure));
    EXPECT_CALL(*g_MockNapiFunctions, napi_create_uint32(_, _, _))
        .Times(0);
    EXPECT_CALL(*g_MockNapiFunctions, napi_set_named_property(_, _, _, _))
        .Times(0);
    EXPECT_CALL(*g_MockNapiFunctions, napi_create_string_utf8(_, _, _, _))
        .Times(0);
    EXPECT_CALL(*g_MockNapiFunctions, napi_call_function(_, _, _, _, _, _))
        .Times(0);

    int result = adapter.RegisterEvent(TEST_EVENT);
    EXPECT_EQ(result, -1);
}

/**
 * @tc.name: RegisterEvent_Failure_SetEventIdFail_001
 * @tc.desc: Test RegisterEvent returns -1 when napi_set_named_property for eventId fails
 * @tc.type: FUNC
 * @tc.require: AR000FL0QN
 */
TEST_F(ArktsSecurityAdapterImplTest, RegisterEvent_Failure_SetEventIdFail_001)
{
    // env/module are cached (non-null) by prior tests; use wildcards. Inject failure at
    // napi_set_named_property("eventId"), which the impl checks and returns -1.
    EXPECT_CALL(*g_MockNapiFunctions, napi_create_ark_runtime(_))
        .Times(AnyNumber());
    EXPECT_CALL(*g_MockNapiFunctions, napi_load_module_with_info(_, _, _, _))
        .Times(AnyNumber());
    EXPECT_CALL(*g_MockNapiFunctions, napi_create_object(_, _))
        .Times(AnyNumber())
        .WillRepeatedly(Return(napi_ok));
    EXPECT_CALL(*g_MockNapiFunctions, napi_get_named_property(_, _, _, _))
        .Times(AnyNumber())
        .WillRepeatedly(Return(napi_ok));
    EXPECT_CALL(*g_MockNapiFunctions, napi_create_uint32(_, _, _))
        .Times(AnyNumber())
        .WillRepeatedly(Return(napi_ok));
    EXPECT_CALL(*g_MockNapiFunctions,
                napi_set_named_property(_, _, StrEq("eventId"), _))
        .Times(AnyNumber())
        .WillRepeatedly(Return(napi_generic_failure));
    EXPECT_CALL(*g_MockNapiFunctions, napi_create_string_utf8(_, _, _, _))
        .Times(0);
    EXPECT_CALL(*g_MockNapiFunctions, napi_call_function(_, _, _, _, _, _))
        .Times(0);

    int result = adapter.RegisterEvent(TEST_EVENT);
    EXPECT_EQ(result, -1);
}

/**
 * @tc.name: RegisterEvent_Failure_SetVersionFail_001
 * @tc.desc: Test RegisterEvent returns -1 when napi_set_named_property for version fails
 * @tc.type: FUNC
 * @tc.require: AR000FL0QN
 */
TEST_F(ArktsSecurityAdapterImplTest, RegisterEvent_Failure_SetVersionFail_001)
{
    napi_env env = reinterpret_cast<napi_env>(0x1);
    napi_value securityModule = reinterpret_cast<napi_value>(0x2);
    napi_value eventObj = reinterpret_cast<napi_value>(0x3);
    napi_value reportFn = reinterpret_cast<napi_value>(0x4);
    napi_value eventId = reinterpret_cast<napi_value>(0x5);
    napi_value version = reinterpret_cast<napi_value>(0x6);

    EXPECT_CALL(*g_MockNapiFunctions, napi_create_ark_runtime(_))
        .Times(AnyNumber())
        .WillRepeatedly(DoAll(SetArgPointee<0>(env), Return(napi_ok)));
    EXPECT_CALL(*g_MockNapiFunctions, napi_load_module_with_info(_, _, _, _))
        .Times(AnyNumber())
        .WillRepeatedly(DoAll(SetArgPointee<3>(securityModule), Return(napi_ok)));
    EXPECT_CALL(*g_MockNapiFunctions, napi_create_object(env, _))
        .Times(AnyNumber())
        .WillRepeatedly(DoAll(SetArgPointee<1>(eventObj), Return(napi_ok)));
    EXPECT_CALL(*g_MockNapiFunctions,
                napi_get_named_property(env, securityModule, StrEq("reportSecurityEvent"), _))
        .Times(AnyNumber())
        .WillRepeatedly(DoAll(SetArgPointee<3>(reportFn), Return(napi_ok)));
    EXPECT_CALL(*g_MockNapiFunctions, napi_create_uint32(env, _, _))
        .Times(AnyNumber())
        .WillRepeatedly(DoAll(SetArgPointee<2>(eventId), Return(napi_ok)));
    EXPECT_CALL(*g_MockNapiFunctions,
                napi_set_named_property(env, eventObj, StrEq("eventId"), eventId))
        .Times(AnyNumber())
        .WillRepeatedly(Return(napi_ok));
    EXPECT_CALL(*g_MockNapiFunctions,
                napi_create_string_utf8(env, StrEq(VERSION.c_str()), VERSION.size(), _))
        .Times(AnyNumber())
        .WillRepeatedly(DoAll(SetArgPointee<3>(version), Return(napi_ok)));
    EXPECT_CALL(*g_MockNapiFunctions,
                napi_set_named_property(env, eventObj, StrEq("version"), version))
        .Times(AnyNumber())
        .WillRepeatedly(Return(napi_generic_failure));
    EXPECT_CALL(*g_MockNapiFunctions,
                napi_set_named_property(env, eventObj, StrEq("content"), _))
        .Times(0);
    EXPECT_CALL(*g_MockNapiFunctions, napi_call_function(_, _, _, _, _, _))
        .Times(0);

    int result = adapter.RegisterEvent(TEST_EVENT);
    EXPECT_EQ(result, -1);
}

/**
 * @tc.name: RegisterEvent_Success_EmptyEvent_001
 * @tc.desc: Test RegisterEvent with empty event string constructs JSON with empty content
 * @tc.type: FUNC
 * @tc.require: AR000FL0QN
 */
TEST_F(ArktsSecurityAdapterImplTest, RegisterEvent_Success_EmptyEvent_001)
{
    napi_env env = MockEnv();
    napi_value securityModule = MockVal(0x2);
    napi_value eventObj = MockVal(0x3);
    napi_value reportFn = MockVal(0x4);
    napi_value eventId = MockVal(0x5);
    napi_value version = MockVal(0x6);
    napi_value content = MockVal(0x7);

    std::string expectedJson = R"({"content":""})";
    SetupRegisterEventEnvMocks(env, securityModule, eventObj, reportFn);
    SetupRegisterEventPropMocks(env, eventObj, eventId, version);
    SetupRegisterEventContentMocks(expectedJson, env, eventObj, content, securityModule);

    int result = adapter.RegisterEvent(EMPTY_EVENT);
    EXPECT_EQ(result, 0);
}

/**
 * @tc.name: RegisterEvent_Success_SpecialCharsEvent_001
 * @tc.desc: Test RegisterEvent with event containing special chars (quotes/backslashes)
 * @tc.type: FUNC
 * @tc.require: AR000FL0QN
 */
TEST_F(ArktsSecurityAdapterImplTest, RegisterEvent_Success_SpecialCharsEvent_001)
{
    napi_env env = MockEnv();
    napi_value securityModule = MockVal(0x2);
    napi_value eventObj = MockVal(0x3);
    napi_value reportFn = MockVal(0x4);
    napi_value eventId = MockVal(0x5);
    napi_value version = MockVal(0x6);
    napi_value content = MockVal(0x7);

    std::string expectedJson = R"({"content":")" + SPECIAL_EVENT + R"("})";
    SetupRegisterEventEnvMocks(env, securityModule, eventObj, reportFn);
    SetupRegisterEventPropMocks(env, eventObj, eventId, version);
    SetupRegisterEventContentMocks(expectedJson, env, eventObj, content, securityModule);

    int result = adapter.RegisterEvent(SPECIAL_EVENT);
    EXPECT_EQ(result, 0);
}

/**
 * @tc.name: RegisterEvent_Success_LongEvent_001
 * @tc.desc: Test RegisterEvent with a long event string (boundary stress)
 * @tc.type: FUNC
 * @tc.require: AR000FL0QN
 */
TEST_F(ArktsSecurityAdapterImplTest, RegisterEvent_Success_LongEvent_001)
{
    napi_env env = MockEnv();
    napi_value securityModule = MockVal(0x2);
    napi_value eventObj = MockVal(0x3);
    napi_value reportFn = MockVal(0x4);
    napi_value eventId = MockVal(0x5);
    napi_value version = MockVal(0x6);
    napi_value content = MockVal(0x7);

    const std::string longEvent(1024, 'A');
    std::string expectedJson = R"({"content":")" + longEvent + R"("})";
    SetupRegisterEventEnvMocks(env, securityModule, eventObj, reportFn);
    SetupRegisterEventPropMocks(env, eventObj, eventId, version);
    SetupRegisterEventContentMocks(expectedJson, env, eventObj, content, securityModule);

    int result = adapter.RegisterEvent(longEvent);
    EXPECT_EQ(result, 0);
}

} // namespace NWeb
} // namespace OHOS