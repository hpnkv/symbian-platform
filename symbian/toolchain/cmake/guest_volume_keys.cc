// SPDX-License-Identifier: Apache-2.0

#include "guest_volume_keys.h"

namespace std {
bool uncaught_exception();
}

#define __EXCEPTION__
#include <e32base.h>
#undef __EXCEPTION__
#include <e32debug.h>
#include <remconcoreapitarget.h>
#include <remconcoreapitargetobserver.h>
#include <remconinterfaceselector.h>

namespace symbian {
namespace {

class VolumeKeys final : public CActive, public MRemConCoreApiTargetObserver {
 public:
  VolumeKeys(VolumeKeyCallback* absl_nonnull callback,
             void* absl_nullable context)
      : CActive(EPriorityStandard), callback_(callback), context_(context) {
    CActiveScheduler::Add(this);
  }

  void OpenL() {
    selector_ = CRemConInterfaceSelector::NewL();
    RArray<TRemConCoreApiOperationId> operations;
    CleanupClosePushL(operations);
    operations.AppendL(ERemConCoreApiVolumeUp);
    operations.AppendL(ERemConCoreApiVolumeDown);
    target_ = CRemConCoreApiTarget::NewL(*selector_, *this, operations);
    CleanupStack::PopAndDestroy(&operations);
    selector_->OpenTargetL();
  }

  ~VolumeKeys() override {
    Cancel();
    delete selector_;
    pending_.Close();
  }

 private:
  static bool IsVolume(TRemConCoreApiOperationId operation) {
    return operation == ERemConCoreApiVolumeUp ||
           operation == ERemConCoreApiVolumeDown;
  }

  void MrccatoCommand(TRemConCoreApiOperationId operation,
                      TRemConCoreApiButtonAction action) override {
    if (IsVolume(operation) && (action == ERemConCoreApiButtonPress ||
                                action == ERemConCoreApiButtonClick)) {
      callback_(context_, operation == ERemConCoreApiVolumeUp ? 1 : -1);
    }
    if (!IsActive()) {
      Respond(operation);
    } else if (pending_.Append(operation) != KErrNone) {
      RDebug::Printf("RemCon response could not be queued");
    }
  }

  void Respond(TRemConCoreApiOperationId operation) {
    target_->SendResponse(iStatus, operation,
                          IsVolume(operation) ? KErrNone : KErrNotSupported);
    SetActive();
  }

  void RunL() override {
    if (pending_.Count() != 0) {
      const auto operation = pending_[0];
      pending_.Remove(0);
      Respond(operation);
    }
  }

  void DoCancel() override { selector_->SendCancel(ERemConResponse); }

  VolumeKeyCallback* absl_nonnull callback_;
  void* absl_nullable context_;
  CRemConInterfaceSelector* absl_nullable selector_ = nullptr;
  CRemConCoreApiTarget* absl_nullable target_ = nullptr;
  RArray<TRemConCoreApiOperationId> pending_;
};

}  // namespace

CBase* absl_nonnull OpenVolumeKeysL(VolumeKeyCallback* absl_nonnull callback,
                                    void* absl_nullable context) {
  auto* absl_nonnull keys = new (ELeave) VolumeKeys(callback, context);
  CleanupStack::PushL(keys);
  keys->OpenL();
  CleanupStack::Pop(keys);
  return keys;
}

}  // namespace symbian
