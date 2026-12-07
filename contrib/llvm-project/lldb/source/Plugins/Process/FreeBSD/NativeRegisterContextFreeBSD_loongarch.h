//===-- NativeRegisterContextFreeBSD_loongarch.h ----------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#if defined(__loongarch__)

#ifndef lldb_NativeRegisterContextFreeBSD_loongarch_h
#define lldb_NativeRegisterContextFreeBSD_loongarch_h

// clang-format off
#include <sys/types.h>
#include <sys/param.h>
#include <machine/reg.h>
// clang-format on

#include "Plugins/Process/FreeBSD/NativeRegisterContextFreeBSD.h"
#include "Plugins/Process/Utility/NativeRegisterContextDBReg_loongarch.h"
#include "Plugins/Process/Utility/RegisterInfoPOSIX_loongarch64.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace lldb_private {
namespace process_freebsd {

class NativeProcessFreeBSD;

class NativeRegisterContextFreeBSD_loongarch
    : public NativeRegisterContextFreeBSD,
      public NativeRegisterContextDBReg_loongarch {
public:
  NativeRegisterContextFreeBSD_loongarch(const ArchSpec &target_arch,
                                         NativeThreadFreeBSD &native_thread);

  uint32_t GetRegisterSetCount() const override;

  uint32_t GetUserRegisterCount() const override;

  const RegisterSet *GetRegisterSet(uint32_t set) const override;

  Status ReadRegister(const RegisterInfo *reg_info,
                      RegisterValue &reg_value) override;

  Status WriteRegister(const RegisterInfo *reg_info,
                       const RegisterValue &reg_value) override;

  Status ReadAllRegisterValues(lldb::WritableDataBufferSP &data_sp) override;

  Status WriteAllRegisterValues(const lldb::DataBufferSP &data_sp) override;

  llvm::Error
  CopyHardwareWatchpointsFrom(NativeRegisterContextFreeBSD &source) override;

private:
  // m_reg_data follows LLDB's RegisterInfoPOSIX_loongarch64 layout (GPR, FPR,
  // LSX, LASX in that order).  GPR is translated between FreeBSD struct reg
  // (32 GPRs + era + prmd) and LLDB's GPR struct; FPR/LSX/LASX match the
  // kernel ptrace structs byte-for-byte.
  static constexpr size_t kGPROffset = 0;
  static constexpr size_t kFPROffset =
      sizeof(RegisterInfoPOSIX_loongarch64::GPR);
  static constexpr size_t kLSXOffset =
      kFPROffset + sizeof(RegisterInfoPOSIX_loongarch64::FPR);
  static constexpr size_t kLASXOffset =
      kLSXOffset + sizeof(RegisterInfoPOSIX_loongarch64::LSX);
  static constexpr size_t kRegDataSize =
      kLASXOffset + sizeof(RegisterInfoPOSIX_loongarch64::LASX);

  std::array<uint8_t, kRegDataSize> m_reg_data;
  dbreg m_dbreg;
  bool m_read_dbreg;

  Status ReadRegisterSet(uint32_t set);
  Status WriteRegisterSet(uint32_t set);

  llvm::Error ReadHardwareDebugInfo() override;
  llvm::Error WriteHardwareDebugRegs(DREGType hwbType) override;

  RegisterInfoPOSIX_loongarch64 &GetRegisterInfo() const;
};

} // namespace process_freebsd
} // namespace lldb_private

#endif // #ifndef lldb_NativeRegisterContextFreeBSD_loongarch_h

#endif // defined(__loongarch__)
