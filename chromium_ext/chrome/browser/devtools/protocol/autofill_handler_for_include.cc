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

// This file is a self-contained extension to autofill_handler.cc.

#include <memory>
#include <optional>
#include <string>

#include "base/functional/bind.h"
#include "base/logging.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "build/build_config.h"
#include "chrome/browser/devtools/protocol/autofill.h"
#include "chrome/browser/devtools/protocol/autofill_handler.h"
#include "chrome/browser/devtools/protocol/protocol.h"
#include "components/autofill/content/browser/content_autofill_driver.h"
#include "components/autofill/core/browser/data_model/addresses/autofill_profile.h"
#include "components/autofill/core/browser/data_model/payments/credit_card.h"
#include "components/autofill/core/browser/field_type_utils.h"
#include "components/autofill/core/browser/field_types.h"
#include "components/autofill/core/browser/foundations/autofill_manager.h"
#include "components/autofill/core/common/form_data.h"
#include "components/autofill/core/common/unique_ids.h"
#include "content/public/browser/render_frame_host.h"

namespace {

using protocol::Response;

std::optional<autofill::FormData> FindCachedFormForArkWeb(
    content::RenderFrameHost* frame_rfh,
    autofill::FieldGlobalId field_id) {
  for (; frame_rfh; frame_rfh = frame_rfh->GetParent()) {
    auto* driver =
        autofill::ContentAutofillDriver::GetForRenderFrameHost(frame_rfh);
    if (!driver) {
      continue;
    }
    for (const auto& [key, form] :
         driver->GetAutofillManager().form_structures()) {
      for (const auto& field : form->fields()) {
        if (field->global_id() == field_id) {
          // Return the form from the frame closest to the field's frame, so
          // that the same field cached in multiple frames does not resolve
          // to the topmost parent's form data.
          return form->ToFormData();
        }
      }
    }
  }
  return std::nullopt;
}

std::string PayloadKindForLogging(protocol::Autofill::CreditCard* card,
                                  protocol::Autofill::Address* address) {
  if (card) {
    return "card";
  }
  if (address) {
    return "address(fields=" +
           base::NumberToString(address->GetFields()->size()) + ")";
  }
  return "none";
}

std::optional<Response> ValidateTriggerPayloadForArkWeb(
    protocol::Autofill::CreditCard* card,
    protocol::Autofill::Address* address) {
  if (card && address) {
    return Response::InvalidRequest("Card and address cannot both be provided");
  }
  if (!card && !address) {
    return Response::InvalidRequest("Either card or address must be provided");
  }
  return std::nullopt;
}

std::optional<Response> BuildProfileForArkWeb(
    protocol::Autofill::Address& address,
    autofill::AutofillProfile* profile) {
  for (const auto& field : *address.GetFields()) {
    autofill::FieldType type = autofill::TypeNameToFieldType(field->GetName());
    if (!IsAddressType(type)) {
      return Response::InvalidRequest("Unsupported field type: " +
                                      field->GetName());
    }
    profile->SetRawInfo(type, base::UTF8ToUTF16(field->GetValue()));
  }
  return std::nullopt;
}

bool FillCardForArkWeb(autofill::AutofillManager& manager,
                       const autofill::FormData& form,
                       autofill::FieldGlobalId field_id,
                       protocol::Autofill::CreditCard& card) {
  autofill::CreditCard tmp_card;
  tmp_card.SetRawInfo(autofill::CREDIT_CARD_NUMBER,
                      base::UTF8ToUTF16(card.GetNumber()));
  tmp_card.SetRawInfo(autofill::CREDIT_CARD_NAME_FULL,
                      base::UTF8ToUTF16(card.GetName()));
  tmp_card.SetRawInfo(autofill::CREDIT_CARD_EXP_MONTH,
                      base::UTF8ToUTF16(card.GetExpiryMonth()));
  tmp_card.SetRawInfo(autofill::CREDIT_CARD_EXP_4_DIGIT_YEAR,
                      base::UTF8ToUTF16(card.GetExpiryYear()));
  tmp_card.SetRawInfo(autofill::CREDIT_CARD_VERIFICATION_CODE,
                      base::UTF8ToUTF16(card.GetCvc()));
  return manager.FillForDevTools(form, field_id, &tmp_card, nullptr);
}

std::optional<Response> FillAddressForArkWeb(
    autofill::AutofillManager& manager,
    const autofill::FormData& form,
    autofill::FieldGlobalId field_id,
    protocol::Autofill::Address& address) {
  std::string country_code = "US";
  for (const auto& field : *address.GetFields()) {
    if (field->GetName() == "ADDRESS_HOME_COUNTRY") {
      country_code = field->GetValue();
      break;
    }
  }
  autofill::AutofillProfile profile{autofill::AddressCountryCode(country_code)};
  if (std::optional<Response> response =
          BuildProfileForArkWeb(address, &profile)) {
    return response;
  }
  if (manager.FillForDevTools(form, field_id, nullptr, &profile)) {
    return std::nullopt;
  }
  return Response::ServerError("Autofill fill failed");
}

std::optional<Response> FillFormForArkWeb(
    autofill::AutofillManager& manager,
    const autofill::FormData& form,
    autofill::FieldGlobalId field_id,
    protocol::Autofill::CreditCard* card,
    protocol::Autofill::Address* address) {
  if (std::optional<Response> response =
          ValidateTriggerPayloadForArkWeb(card, address)) {
    return response;
  }
  if (!card) {
    return FillAddressForArkWeb(manager, form, field_id, *address);
  }
  if (FillCardForArkWeb(manager, form, field_id, *card)) {
    return std::nullopt;
  }
  return Response::ServerError("Autofill fill failed");
}

}  // namespace

// The AutofillHandler member function definitions below are skipped when this
// fragment is included from the unit test: the test links against the
// production autofill_handler.o (which already defines them) and only reuses
// the anonymous-namespace helpers above.
#ifndef AUTOFILL_HANDLER_FOR_INCLUDE_NO_HANDLER_DEFS

void AutofillHandler::ContinueTriggerForArkWeb(
    content::RenderFrameHost* frame_rfh,
    int field_id,
    std::optional<String> frame_id,
    std::unique_ptr<protocol::Autofill::CreditCard> card,
    std::unique_ptr<protocol::Autofill::Address> address,
    std::unique_ptr<TriggerCallback> callback,
    bool success) {
  LOG(DEBUG) << "ContinueTriggerForArkWeb: field_id=" << field_id
             << ", payload=" << PayloadKindForLogging(card.get(), address.get())
             << ", has_frame_id=" << frame_id.has_value()
             << ", success=" << success;
  if (!success) {
    LOG(WARNING) << "ContinueTriggerForArkWeb: form extraction failed, field_id="
                 << field_id;
    callback->sendFailure(
        Response::ServerError("Form extraction did not complete"));
    return;
  }
  autofill::FieldGlobalId global_field_id{
      autofill::LocalFrameToken(frame_rfh->GetFrameToken().value()),
      autofill::FieldRendererId(field_id)};
  auto* driver =
      autofill::ContentAutofillDriver::GetForRenderFrameHost(frame_rfh);
  if (!driver) {
    LOG(WARNING) << "ContinueTriggerForArkWeb: driver is null, field_id="
                 << field_id;
    callback->sendFailure(
        Response::ServerError("RenderFrameHost is being destroyed"));
    return;
  }
  if (std::optional<autofill::FormData> form =
          FindCachedFormForArkWeb(frame_rfh, global_field_id)) {
    LOG(DEBUG) << "ContinueTriggerForArkWeb: cached form hit, field_count="
               << form->fields().size() << ", field_id=" << field_id;
    if (std::optional<Response> response =
            FillFormForArkWeb(driver->GetAutofillManager(), *form,
                              global_field_id, card.get(), address.get())) {
      LOG(WARNING) << "ContinueTriggerForArkWeb: fill failed, field_id="
                   << field_id << ", error=" << response->Message();
      callback->sendFailure(*response);
    } else {
      LOG(DEBUG) << "ContinueTriggerForArkWeb: fill success, field_id="
                 << field_id;
      callback->sendSuccess();
    }
    return;
  }
  LOG(DEBUG) << "ContinueTriggerForArkWeb: no cached form, request extraction, "
                "field_id="
             << field_id;
  RequestFormExtractionForArkWeb(driver, global_field_id, std::move(card),
                                 std::move(address), std::move(callback));
}

void AutofillHandler::RequestFormExtractionForArkWeb(
    autofill::ContentAutofillDriver* driver,
    autofill::FieldGlobalId field_id,
    std::unique_ptr<protocol::Autofill::CreditCard> card,
    std::unique_ptr<protocol::Autofill::Address> address,
    std::unique_ptr<TriggerCallback> callback) {
  driver->browser_events().ExtractFormWithField(
      field_id,
      base::BindOnce(&AutofillHandler::OnFormExtractedForArkWeb,
                     weak_ptr_factory_.GetWeakPtr(), field_id, std::move(card),
                     std::move(address), std::move(callback)));
}

void AutofillHandler::OnFormExtractedForArkWeb(
    autofill::FieldGlobalId field_id,
    std::unique_ptr<protocol::Autofill::CreditCard> card,
    std::unique_ptr<protocol::Autofill::Address> address,
    std::unique_ptr<TriggerCallback> callback,
    autofill::AutofillDriver* host_frame_driver,
    const std::optional<autofill::FormData>& form) {
  LOG(DEBUG) << "OnFormExtractedForArkWeb: has_form=" << form.has_value()
             << ", has_driver=" << (host_frame_driver != nullptr)
             << ", payload="
             << PayloadKindForLogging(card.get(), address.get());
  if (!form) {
    LOG(WARNING) << "OnFormExtractedForArkWeb: field not found";
    callback->sendFailure(Response::InvalidRequest("Field not found"));
    return;
  }
  if (!host_frame_driver) {
    LOG(WARNING) << "OnFormExtractedForArkWeb: host frame driver is null";
    callback->sendFailure(
        Response::ServerError("AutofillManager is being destroyed"));
    return;
  }
  if (std::optional<Response> response =
          FillFormForArkWeb(host_frame_driver->GetAutofillManager(), *form,
                            field_id, card.get(), address.get())) {
    LOG(WARNING) << "OnFormExtractedForArkWeb: fill failed after extraction, "
                    "field_count="
                 << form->fields().size()
                 << ", error=" << response->Message();
    callback->sendFailure(*response);
    return;
  }
  callback->sendSuccess();
}

#endif  // AUTOFILL_HANDLER_FOR_INCLUDE_NO_HANDLER_DEFS
