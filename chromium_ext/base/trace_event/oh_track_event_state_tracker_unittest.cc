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

#include "base/trace_event/oh_track_event_state_tracker.h"

#include <cstdint>
#include <string>
#include <vector>

#include "base/time/time.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "perfetto/tracing/internal/track_event_internal.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"
#include "protos/perfetto/trace/trace_packet_defaults.pbzero.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace base::hitrace {

namespace {

namespace pbzero = ::perfetto::protos::pbzero;

// Captured copy of the (transient) ParsedTrackEvent delivered to the delegate.
struct CapturedEvent {
  std::string name;
  std::string category;
  HiTraceEventType type = HiTraceEventType::UNSUPPORTED;
  uint64_t timestamp_ns = 0;
  uint64_t duration_ns = 0;
  int64_t counter_value = 0;
  int64_t async_id = 0;
  int32_t legacy_phase = 0;
  uint64_t name_hash = 0;
  size_t stack_depth = 0;
  std::vector<std::string> debug_params;
};

class MockDelegate : public OHTrackEventStateTracker::Delegate {
 public:
  MOCK_METHOD(OHTrackEventStateTracker::SessionState*,
              GetSessionState,
              (),
              (override));
  MOCK_METHOD(void,
              OnTrackUpdated,
              (OHTrackEventStateTracker::Track&),
              (override));
  MOCK_METHOD(void,
              OnTrackEvent,
              (const OHTrackEventStateTracker::Track&,
               const OHTrackEventStateTracker::ParsedTrackEvent&),
              (override));
};

}  // namespace

class OHTrackEventStateTrackerTest : public testing::Test {
 protected:
  void SetUp() override {
    ON_CALL(delegate_, GetSessionState())
        .WillByDefault(testing::Return(&session_state_));
    ON_CALL(delegate_, OnTrackEvent(testing::_, testing::_))
        .WillByDefault(testing::Invoke(
            [this](const OHTrackEventStateTracker::Track& track,
                   const OHTrackEventStateTracker::ParsedTrackEvent& event) {
              captured_.track_available = true;
              captured_.event.name =
                  std::string(event.name.data ? event.name.data : "",
                              event.name.data ? event.name.size : 0);
              captured_.event.category =
                  std::string(event.category.data ? event.category.data : "",
                              event.category.data ? event.category.size : 0);
              captured_.event.type = event.hitrace_type;
              captured_.event.timestamp_ns = event.timestamp_ns;
              captured_.event.duration_ns = event.duration_ns;
              captured_.event.counter_value = event.counter_value;
              captured_.event.async_id = event.async_id;
              captured_.event.legacy_phase = event.legacy_phase;
              captured_.event.name_hash = event.name_hash;
              captured_.event.stack_depth = event.stack_depth;
              captured_.event.debug_params = event.debug_params;
            }));
  }

  // Serializes a TracePacket built by |filler| into bytes that can be fed to
  // TracePacket::Decoder.
  template <typename F>
  static std::string MakePacket(F filler) {
    protozero::HeapBuffered<pbzero::TracePacket> packet;
    filler(packet.get());
    return packet.SerializeAsString();
  }

  // Builds an event packet and pushes it through the tracker.
  void ProcessPacket(const std::string& bytes) {
    pbzero::TracePacket::Decoder packet(bytes);
    OHTrackEventStateTracker::ProcessTracePacket(delegate_, sequence_state_,
                                                 packet);
  }

  struct {
    bool track_available = false;
    CapturedEvent event;
  } captured_;

  MockDelegate delegate_;
  OHTrackEventStateTracker::SessionState session_state_;
  OHTrackEventStateTracker::SequenceState sequence_state_;
};

// No track_event in the packet: no callback, incremental state established.
TEST_F(OHTrackEventStateTrackerTest, ProcessTracePacket_NoTrackEvent) {
  std::string bytes = MakePacket([](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
  });
  EXPECT_CALL(delegate_, OnTrackEvent(testing::_, testing::_)).Times(0);
  ProcessPacket(bytes);
  EXPECT_TRUE(sequence_state_.established);
}

// Plain TYPE_INSTANT event with inline name/category.
TEST_F(OHTrackEventStateTrackerTest, InstantEvent_InlineName) {
  std::string bytes = MakePacket([](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    packet->set_timestamp(1000u);
    auto* event = packet->set_track_event();
    event->set_type(pbzero::TrackEvent::TYPE_INSTANT);
    event->set_name("instant_event");
    event->add_categories("my_category");
  });
  EXPECT_CALL(delegate_, OnTrackEvent(testing::_, testing::_)).Times(1);
  ProcessPacket(bytes);
  EXPECT_EQ(captured_.event.type, HiTraceEventType::INSTANT);
  EXPECT_EQ(captured_.event.name, "instant_event");
  EXPECT_EQ(captured_.event.category, "my_category");
  EXPECT_EQ(captured_.event.timestamp_ns, 1000u);
  EXPECT_NE(captured_.event.name_hash, 0u);
}

// TYPE_INSTANT with interned name/category resolution.
TEST_F(OHTrackEventStateTrackerTest, InstantEvent_InternedStrings) {
  std::string interned = MakePacket([](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    auto* interned_data = packet->set_interned_data();
    auto* event_name = interned_data->add_event_names();
    event_name->set_iid(10u);
    event_name->set_name("interned_name");
    auto* category = interned_data->add_event_categories();
    category->set_iid(20u);
    category->set_name("interned_category");
  });
  EXPECT_CALL(delegate_, OnTrackEvent(testing::_, testing::_)).Times(0);
  ProcessPacket(interned);

  std::string event_bytes = MakePacket([](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    auto* event = packet->set_track_event();
    event->set_type(pbzero::TrackEvent::TYPE_INSTANT);
    event->set_name_iid(10u);
    event->add_category_iids(20u);
  });
  EXPECT_CALL(delegate_, OnTrackEvent(testing::_, testing::_)).Times(1);
  ProcessPacket(event_bytes);
  EXPECT_EQ(captured_.event.name, "interned_name");
  EXPECT_EQ(captured_.event.category, "interned_category");
}

// TYPE_COUNTER with int / double / missing counter values.
TEST_F(OHTrackEventStateTrackerTest, CounterEvent_CounterValues) {
  std::string bytes = MakePacket([](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    auto* event = packet->set_track_event();
    event->set_type(pbzero::TrackEvent::TYPE_COUNTER);
    event->set_counter_value(42);
  });
  EXPECT_CALL(delegate_, OnTrackEvent(testing::_, testing::_))
      .Times(3);  // int / double / missing counter values all dispatch.
  ProcessPacket(bytes);
  EXPECT_EQ(captured_.event.type, HiTraceEventType::COUNTER);
  EXPECT_EQ(captured_.event.counter_value, 42);

  bytes = MakePacket([](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    auto* event = packet->set_track_event();
    event->set_type(pbzero::TrackEvent::TYPE_COUNTER);
    event->set_double_counter_value(7.5);
  });
  ProcessPacket(bytes);
  EXPECT_EQ(captured_.event.counter_value, 7);

  bytes = MakePacket([](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    auto* event = packet->set_track_event();
    event->set_type(pbzero::TrackEvent::TYPE_COUNTER);
  });
  ProcessPacket(bytes);
  EXPECT_EQ(captured_.event.counter_value, 0);
}

// SLICE_BEGIN / SLICE_END map to UNSUPPORTED in MapPhaseToHiTraceType and are
// dropped before the state machine runs; no callback, no stack changes.
TEST_F(OHTrackEventStateTrackerTest, SliceBeginEnd_NotIntercepted) {
  std::string begin = MakePacket([](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    auto* event = packet->set_track_event();
    event->set_type(pbzero::TrackEvent::TYPE_SLICE_BEGIN);
    event->set_name("slice");
  });
  std::string end = MakePacket([](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    auto* event = packet->set_track_event();
    event->set_type(pbzero::TrackEvent::TYPE_SLICE_END);
  });
  EXPECT_CALL(delegate_, OnTrackEvent(testing::_, testing::_)).Times(0);
  ProcessPacket(begin);
  ProcessPacket(end);
  EXPECT_TRUE(sequence_state_.track.stack.empty());
}

// Invalid event type goes through the MapPhaseToHiTraceType "non-legacy"
// default branch and is dropped.
TEST_F(OHTrackEventStateTrackerTest, UnknownEventType_Dropped) {
  std::string bytes = MakePacket([](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    auto* event = packet->set_track_event();
    event->set_type(static_cast<pbzero::TrackEvent::Type>(99));
  });
  EXPECT_CALL(delegate_, OnTrackEvent(testing::_, testing::_)).Times(0);
  ProcessPacket(bytes);
}

// TYPE_UNSPECIFIED with no legacy phase is dropped.
TEST_F(OHTrackEventStateTrackerTest, UnspecifiedEvent_NoLegacyPhase) {
  std::string bytes = MakePacket([](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    packet->set_track_event();  // No type, no legacy event.
  });
  EXPECT_CALL(delegate_, OnTrackEvent(testing::_, testing::_)).Times(0);
  ProcessPacket(bytes);
}

// Legacy async events: 'S'/'F'/'T' with id resolution from unscoped/local id.
TEST_F(OHTrackEventStateTrackerTest, LegacyAsyncEvents) {
  std::string begin = MakePacket([](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    auto* event = packet->set_track_event();
    auto* legacy = event->set_legacy_event();
    legacy->set_phase('S');
    legacy->set_unscoped_id(77u);
  });
  EXPECT_CALL(delegate_, OnTrackEvent(testing::_, testing::_))
      .Times(3);  // 'S' / 'F' / 'T' all dispatch.
  ProcessPacket(begin);
  EXPECT_EQ(captured_.event.type, HiTraceEventType::ASYNC_BEGIN);
  EXPECT_EQ(captured_.event.async_id, 77);
  EXPECT_EQ(captured_.event.legacy_phase, static_cast<int32_t>('S'));

  std::string end = MakePacket([](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    auto* event = packet->set_track_event();
    auto* legacy = event->set_legacy_event();
    legacy->set_phase('F');
    legacy->set_local_id(88u);
  });
  ProcessPacket(end);
  EXPECT_EQ(captured_.event.type, HiTraceEventType::ASYNC_END);
  EXPECT_EQ(captured_.event.async_id, 88);

  std::string step = MakePacket([](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    auto* event = packet->set_track_event();
    auto* legacy = event->set_legacy_event();
    legacy->set_phase('T');
    legacy->set_global_id(99u);
  });
  ProcessPacket(step);
  EXPECT_EQ(captured_.event.type, HiTraceEventType::ASYNC_STEP);
  EXPECT_EQ(captured_.event.async_id, 99);
}

// Legacy nestable async begin/end/instant: 'b'/'e'/'n'.
TEST_F(OHTrackEventStateTrackerTest, LegacyNestableAsyncEvents) {
  std::string begin = MakePacket([](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    auto* event = packet->set_track_event();
    auto* legacy = event->set_legacy_event();
    legacy->set_phase('b');
  });
  ProcessPacket(begin);
  EXPECT_EQ(captured_.event.type, HiTraceEventType::ASYNC_BEGIN);

  std::string end = MakePacket([](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    auto* event = packet->set_track_event();
    auto* legacy = event->set_legacy_event();
    legacy->set_phase('e');
  });
  ProcessPacket(end);
  EXPECT_EQ(captured_.event.type, HiTraceEventType::ASYNC_END);

  std::string instant = MakePacket([](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    auto* event = packet->set_track_event();
    auto* legacy = event->set_legacy_event();
    legacy->set_phase('n');
  });
  ProcessPacket(instant);
  EXPECT_EQ(captured_.event.type, HiTraceEventType::INSTANT);
}

// Legacy async events without ids (async_id stays 0) and unsupported phases.
TEST_F(OHTrackEventStateTrackerTest, LegacyUnsupportedPhases) {
  const char kPhases[] = {'B', 'E', 'X', 's', 't', 'f', 'M', 'v', 'c', 'Z'};
  for (char phase : kPhases) {
    std::string bytes = MakePacket([phase](pbzero::TracePacket* packet) {
      packet->set_trusted_packet_sequence_id(1u);
      auto* event = packet->set_track_event();
      auto* legacy = event->set_legacy_event();
      legacy->set_phase(phase);
    });
    EXPECT_CALL(delegate_, OnTrackEvent(testing::_, testing::_)).Times(0);
    ProcessPacket(bytes);
    testing::Mock::VerifyAndClearExpectations(&delegate_);
  }
}

// Legacy phases mapped to INSTANT: 'I' (with scope), 'N'/'O'/'D', 'P', 'R'.
TEST_F(OHTrackEventStateTrackerTest, LegacyInstantPhases) {
  std::string bytes = MakePacket([](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    auto* event = packet->set_track_event();
    auto* legacy = event->set_legacy_event();
    legacy->set_phase('I');
    legacy->set_instant_event_scope(
        pbzero::TrackEvent::LegacyEvent::SCOPE_PROCESS);
  });
  EXPECT_CALL(delegate_, OnTrackEvent(testing::_, testing::_))
      .Times(6);  // 'I' plus 'N'/'O'/'D'/'P'/'R' all dispatch as INSTANT.
  ProcessPacket(bytes);
  EXPECT_EQ(captured_.event.type, HiTraceEventType::INSTANT);
  ASSERT_EQ(captured_.event.debug_params.size(), 1u);
  EXPECT_EQ(captured_.event.debug_params[0], "scope=PROCESS");

  for (char phase : {'N', 'O', 'D', 'P', 'R'}) {
    std::string phase_bytes = MakePacket([phase](pbzero::TracePacket* packet) {
      packet->set_trusted_packet_sequence_id(1u);
      auto* event = packet->set_track_event();
      auto* legacy = event->set_legacy_event();
      legacy->set_phase(phase);
    });
    ProcessPacket(phase_bytes);
    EXPECT_EQ(captured_.event.type, HiTraceEventType::INSTANT)
        << "phase " << phase;
  }
}

// Debug annotations across all value types + interned annotation names.
TEST_F(OHTrackEventStateTrackerTest, DebugAnnotationValueTypes) {
  std::string interned = MakePacket([](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    auto* interned_data = packet->set_interned_data();
    auto* name = interned_data->add_debug_annotation_names();
    name->set_iid(5u);
    name->set_name("bool_param");
  });
  ProcessPacket(interned);

  std::string bytes = MakePacket([](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    auto* event = packet->set_track_event();
    event->set_type(pbzero::TrackEvent::TYPE_INSTANT);
    auto* a1 = event->add_debug_annotations();
    a1->set_name_iid(5u);
    a1->set_bool_value(true);
    auto* a2 = event->add_debug_annotations();
    a2->set_name("uint_param");
    a2->set_uint_value(7u);
    auto* a3 = event->add_debug_annotations();
    a3->set_name("int_param");
    a3->set_int_value(-3);
    auto* a4 = event->add_debug_annotations();
    a4->set_name("double_param");
    a4->set_double_value(2.5);
    auto* a5 = event->add_debug_annotations();
    a5->set_name("string_param");
    a5->set_string_value("hello");
    auto* a6 = event->add_debug_annotations();
    a6->set_name("pointer_param");
    a6->set_pointer_value(0x1234);
    auto* a7 = event->add_debug_annotations();
    a7->set_name("json_param");
    a7->set_legacy_json_value(R"({"k":"v"})");
    // Annotation without a name is skipped.
    auto* a8 = event->add_debug_annotations();
    a8->set_int_value(11);
  });
  EXPECT_CALL(delegate_, OnTrackEvent(testing::_, testing::_)).Times(1);
  ProcessPacket(bytes);
  const auto& params = captured_.event.debug_params;
  ASSERT_EQ(params.size(), 7u);
  EXPECT_EQ(params[0], "bool_param=true");
  EXPECT_EQ(params[1], "uint_param=7");
  EXPECT_EQ(params[2], "int_param=-3");
  EXPECT_EQ(params[3], "double_param=2.500000");
  EXPECT_EQ(params[4], "string_param=hello");
  EXPECT_EQ(params[5], "pointer_param=0x1234");
  EXPECT_EQ(params[6], R"(json_param={"k":"v"})");
}

// TrackDescriptor registers a session track; the sequence default track is
// synced when the uuid matches; events look the track up by uuid.
TEST_F(OHTrackEventStateTrackerTest, TrackDescriptorRegistersSessionTrack) {
  std::string descriptor = MakePacket([](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    auto* defaults = packet->set_trace_packet_defaults();
    auto* te_defaults = defaults->set_track_event_defaults();
    te_defaults->set_track_uuid(4242u);
    auto* td = packet->set_track_descriptor();
    td->set_uuid(4242u);
    td->set_name("web_thread");
  });
  EXPECT_CALL(delegate_, OnTrackUpdated(testing::_)).Times(1);
  ProcessPacket(descriptor);
  ASSERT_EQ(session_state_.tracks.size(), 1u);
  EXPECT_EQ(session_state_.tracks[4242u].name, "web_thread");
  // Sequence default track synced from the descriptor with a matching uuid.
  EXPECT_EQ(sequence_state_.track.uuid, 4242u);
  EXPECT_EQ(sequence_state_.track.name, "web_thread");

  std::string event_bytes = MakePacket([](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    auto* event = packet->set_track_event();
    event->set_type(pbzero::TrackEvent::TYPE_INSTANT);
    event->set_track_uuid(4242u);
    event->set_name("on_track");
  });
  EXPECT_CALL(delegate_, OnTrackEvent(testing::_, testing::_)).Times(1);
  ProcessPacket(event_bytes);
  EXPECT_EQ(captured_.event.name, "on_track");
}

// TrackDescriptor with process/thread descriptors fills pid/tid and falls
// back to process_name / thread_name when the track name is unset.
TEST_F(OHTrackEventStateTrackerTest, TrackDescriptorProcessAndThread) {
  std::string process_bytes = MakePacket([](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    auto* td = packet->set_track_descriptor();
    td->set_uuid(1u);
    auto* process = td->set_process();
    process->set_pid(100);
    process->set_process_name("process_name");
  });
  ProcessPacket(process_bytes);
  EXPECT_EQ(session_state_.tracks[1u].pid, 100);
  EXPECT_EQ(session_state_.tracks[1u].name, "process_name");

  std::string thread_bytes = MakePacket([](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    auto* td = packet->set_track_descriptor();
    td->set_uuid(2u);
    auto* thread = td->set_thread();
    thread->set_pid(100);
    thread->set_tid(200);
    thread->set_thread_name("thread_name");
  });
  ProcessPacket(thread_bytes);
  EXPECT_EQ(session_state_.tracks[2u].pid, 100);
  EXPECT_EQ(session_state_.tracks[2u].tid, 200);
  EXPECT_EQ(session_state_.tracks[2u].name, "thread_name");

  // Static name fallback.
  std::string static_name_bytes = MakePacket([](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    auto* td = packet->set_track_descriptor();
    td->set_uuid(3u);
    td->set_static_name("static_name");
  });
  ProcessPacket(static_name_bytes);
  EXPECT_EQ(session_state_.tracks[3u].name, "static_name");
}

// Unknown track uuid on an event falls back to the sequence default track.
TEST_F(OHTrackEventStateTrackerTest, UnknownTrackUuidFallsBackToDefault) {
  std::string bytes = MakePacket([](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    auto* event = packet->set_track_event();
    event->set_type(pbzero::TrackEvent::TYPE_INSTANT);
    event->set_track_uuid(999999u);
    event->set_name("fallback");
  });
  EXPECT_CALL(delegate_, OnTrackEvent(testing::_, testing::_)).Times(1);
  ProcessPacket(bytes);
  EXPECT_EQ(captured_.event.name, "fallback");
}

// Incremental timestamps accumulate against most_recent_absolute_time_ns.
TEST_F(OHTrackEventStateTrackerTest, IncrementalClockTimestamps) {
  constexpr uint64_t kClockIdIncremental =
      ::perfetto::internal::TrackEventIncrementalState::kClockIdIncremental;
  std::string first = MakePacket([&](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    packet->set_timestamp(100u);
    packet->set_timestamp_clock_id(kClockIdIncremental);
    auto* event = packet->set_track_event();
    event->set_type(pbzero::TrackEvent::TYPE_INSTANT);
    event->set_name("t1");
  });
  ProcessPacket(first);
  EXPECT_EQ(captured_.event.timestamp_ns, 100u);
  EXPECT_EQ(sequence_state_.most_recent_absolute_time_ns, 100u);

  std::string second = MakePacket([&](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    packet->set_timestamp(50u);
    packet->set_timestamp_clock_id(kClockIdIncremental);
    auto* event = packet->set_track_event();
    event->set_type(pbzero::TrackEvent::TYPE_INSTANT);
    event->set_name("t2");
  });
  ProcessPacket(second);
  EXPECT_EQ(captured_.event.timestamp_ns, 150u);
  EXPECT_EQ(sequence_state_.most_recent_absolute_time_ns, 150u);
}

// SEQ_INCREMENTAL_STATE_CLEARED wave-clear drops session tracks only after
// the sequence is established and the wave window has elapsed.
TEST_F(OHTrackEventStateTrackerTest, IncrementalStateClear_WaveClear) {
  // Register a session track.
  std::string descriptor = MakePacket([](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    auto* td = packet->set_track_descriptor();
    td->set_uuid(7u);
  });
  ProcessPacket(descriptor);
  ASSERT_EQ(session_state_.tracks.size(), 1u);
  EXPECT_TRUE(sequence_state_.established);

  // Wave window not elapsed: tracks survive the clear.
  session_state_.last_tracks_clear = base::TimeTicks::Now();
  std::string clear_recent = MakePacket([](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    packet->set_sequence_flags(
        pbzero::TracePacket::SEQ_INCREMENTAL_STATE_CLEARED);
  });
  ProcessPacket(clear_recent);
  EXPECT_EQ(session_state_.tracks.size(), 1u);

  // Wave window elapsed (simulate by back-dating the last clear): tracks are
  // dropped.
  auto descriptor2 = MakePacket([](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    auto* td = packet->set_track_descriptor();
    td->set_uuid(8u);
  });
  ProcessPacket(descriptor2);
  ASSERT_EQ(session_state_.tracks.size(), 2u);
  session_state_.last_tracks_clear =
      base::TimeTicks::Now() - base::Milliseconds(61000);
  ProcessPacket(clear_recent);
  EXPECT_TRUE(session_state_.tracks.empty());
}

// LRU eviction keeps the track count bounded at 4096 and protects the track
// being processed.
TEST_F(OHTrackEventStateTrackerTest, LruEvictionKeepsTrackCountBounded) {
  constexpr size_t kMaxSessions = 4096;
  for (uint64_t uuid = 1; uuid <= kMaxSessions + 2; ++uuid) {
    std::string bytes = MakePacket([uuid](pbzero::TracePacket* packet) {
      packet->set_trusted_packet_sequence_id(1u);
      auto* td = packet->set_track_descriptor();
      td->set_uuid(uuid);
    });
    ProcessPacket(bytes);
  }
  EXPECT_LE(session_state_.tracks.size(), kMaxSessions);
}

// A null session state is tolerated by the event and descriptor paths.
TEST_F(OHTrackEventStateTrackerTest, NullSessionStateIsTolerated) {
  ON_CALL(delegate_, GetSessionState()).WillByDefault(testing::Return(nullptr));

  std::string event_bytes = MakePacket([](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    auto* event = packet->set_track_event();
    event->set_type(pbzero::TrackEvent::TYPE_INSTANT);
    event->set_track_uuid(1u);
    event->set_name("no_session");
  });
  // The tracker bails out early on null session state
  // ("session_state is nullptr"); the event is NOT dispatched.
  EXPECT_CALL(delegate_, OnTrackEvent(testing::_, testing::_)).Times(0);
  ProcessPacket(event_bytes);

  std::string descriptor = MakePacket([](pbzero::TracePacket* packet) {
    packet->set_trusted_packet_sequence_id(1u);
    auto* td = packet->set_track_descriptor();
    td->set_uuid(2u);
  });
  EXPECT_CALL(delegate_, OnTrackUpdated(testing::_)).Times(0);
  ProcessPacket(descriptor);
}

}  // namespace base::hitrace
