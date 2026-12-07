//===-- NativeRegisterContextFreeBSD_loongarch.cpp --------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#if defined(__loongarch__)

#include "NativeRegisterContextFreeBSD_loongarch.h"

#include "lldb/Utility/DataBufferHeap.h"
#include "lldb/Utility/Endian.h"
#include "lldb/Utility/RegisterValue.h"
#include "lldb/Utility/Status.h"

#include "Plugins/Process/FreeBSD/NativeProcessFreeBSD.h"
#include "Plugins/Process/POSIX/ProcessPOSIXLog.h"
#include "Plugins/Process/Utility/RegisterInfoPOSIX_loongarch64.h"

// clang-format off
#include <sys/param.h>
#include <sys/ptrace.h>
#include <sys/types.h>
#include <sys/uio.h>
#include <machine/elf.h>
#include <machine/reg.h>
// clang-format on

#include <cassert>
#include <cerrno>
#include <cinttypes>
#include <cstddef>
#include <cstring>

using namespace lldb;
using namespace lldb_private;
using namespace lldb_private::process_freebsd;

static_assert(offsetof(reg, era) == 32 * sizeof(uint64_t),
              "FreeBSD struct reg GPR layout mismatch");
static_assert(sizeof(fpreg) == sizeof(RegisterInfoPOSIX_loongarch64::FPR),
              "FreeBSD struct fpreg layout mismatch");
static_assert(sizeof(lsxreg) == sizeof(RegisterInfoPOSIX_loongarch64::LSX),
              "FreeBSD struct lsxreg layout mismatch");
static_assert(sizeof(lasxreg) == sizeof(RegisterInfoPOSIX_loongarch64::LASX),
              "FreeBSD struct lasxreg layout mismatch");

static bool IsNonZero(const uint8_t *buf, size_t len) {
  for (size_t i = 0; i < len; ++i) {
    if (buf[i] != 0)
      return true;
  }
  return false;
}

NativeRegisterContextFreeBSD *
NativeRegisterContextFreeBSD::CreateHostNativeRegisterContextFreeBSD(
    const ArchSpec &target_arch, NativeThreadFreeBSD &native_thread) {
  return new NativeRegisterContextFreeBSD_loongarch(target_arch, native_thread);
}

NativeRegisterContextFreeBSD_loongarch::NativeRegisterContextFreeBSD_loongarch(
    const ArchSpec &target_arch, NativeThreadFreeBSD &native_thread)
    : NativeRegisterContextRegisterInfo(
          native_thread, new RegisterInfoPOSIX_loongarch64(target_arch, 0)),
      NativeRegisterContextDBReg_loongarch(), m_read_dbreg(false) {
  m_reg_data.fill(0);
  ::memset(&m_dbreg, 0, sizeof(m_dbreg));
  ::memset(&m_hbp_regs, 0, sizeof(m_hbp_regs));
  ::memset(&m_hwp_regs, 0, sizeof(m_hwp_regs));
  m_max_hbp_supported = 0;
  m_max_hwp_supported = 0;
}

RegisterInfoPOSIX_loongarch64 &
NativeRegisterContextFreeBSD_loongarch::GetRegisterInfo() const {
  return static_cast<RegisterInfoPOSIX_loongarch64 &>(
      *m_register_info_interface_up);
}

uint32_t NativeRegisterContextFreeBSD_loongarch::GetRegisterSetCount() const {
  return GetRegisterInfo().GetRegisterSetCount();
}

const RegisterSet *
NativeRegisterContextFreeBSD_loongarch::GetRegisterSet(uint32_t set) const {
  return GetRegisterInfo().GetRegisterSet(set);
}

uint32_t NativeRegisterContextFreeBSD_loongarch::GetUserRegisterCount() const {
  uint32_t count = 0;
  for (uint32_t set = 0; set < GetRegisterSetCount(); ++set)
    count += GetRegisterSet(set)->num_registers;
  return count;
}

Status NativeRegisterContextFreeBSD_loongarch::ReadRegisterSet(uint32_t set) {
  switch (set) {
  case RegisterInfoPOSIX_loongarch64::GPRegSet: {
    struct reg fb_regs;
    Status error = NativeProcessFreeBSD::PtraceWrapper(
        PT_GETREGS, m_thread.GetID(), &fb_regs);
    if (error.Fail())
      return error;

    auto *gpr = reinterpret_cast<RegisterInfoPOSIX_loongarch64::GPR *>(
        m_reg_data.data() + kGPROffset);
    ::memset(gpr, 0, sizeof(*gpr));
    ::memcpy(gpr->gpr, &fb_regs, sizeof(gpr->gpr));
    gpr->csr_era = fb_regs.era;
    return error;
  }
  case RegisterInfoPOSIX_loongarch64::FPRegSet:
    return NativeProcessFreeBSD::PtraceWrapper(
        PT_GETFPREGS, m_thread.GetID(), m_reg_data.data() + kFPROffset);
  case RegisterInfoPOSIX_loongarch64::LSXRegSet: {
    struct iovec iov = {m_reg_data.data() + kLSXOffset, sizeof(lsxreg)};
    return NativeProcessFreeBSD::PtraceWrapper(PT_GETREGSET, m_thread.GetID(),
                                               &iov, NT_LOONGARCH_LSX);
  }
  case RegisterInfoPOSIX_loongarch64::LASXRegSet: {
    struct iovec iov = {m_reg_data.data() + kLASXOffset, sizeof(lasxreg)};
    return NativeProcessFreeBSD::PtraceWrapper(PT_GETREGSET, m_thread.GetID(),
                                               &iov, NT_LOONGARCH_LASX);
  }
  }
  llvm_unreachable("NativeRegisterContextFreeBSD_loongarch::ReadRegisterSet");
}

Status NativeRegisterContextFreeBSD_loongarch::WriteRegisterSet(uint32_t set) {
  switch (set) {
  case RegisterInfoPOSIX_loongarch64::GPRegSet: {
    const auto *gpr =
        reinterpret_cast<const RegisterInfoPOSIX_loongarch64::GPR *>(
            m_reg_data.data() + kGPROffset);
    struct reg fb_regs;
    ::memset(&fb_regs, 0, sizeof(fb_regs));
    ::memcpy(&fb_regs, gpr->gpr, sizeof(gpr->gpr));
    fb_regs.era = gpr->csr_era;
    return NativeProcessFreeBSD::PtraceWrapper(PT_SETREGS, m_thread.GetID(),
                                               &fb_regs);
  }
  case RegisterInfoPOSIX_loongarch64::FPRegSet:
    return NativeProcessFreeBSD::PtraceWrapper(
        PT_SETFPREGS, m_thread.GetID(), m_reg_data.data() + kFPROffset);
  case RegisterInfoPOSIX_loongarch64::LSXRegSet: {
    struct iovec iov = {m_reg_data.data() + kLSXOffset, sizeof(lsxreg)};
    return NativeProcessFreeBSD::PtraceWrapper(PT_SETREGSET, m_thread.GetID(),
                                               &iov, NT_LOONGARCH_LSX);
  }
  case RegisterInfoPOSIX_loongarch64::LASXRegSet: {
    struct iovec iov = {m_reg_data.data() + kLASXOffset, sizeof(lasxreg)};
    return NativeProcessFreeBSD::PtraceWrapper(PT_SETREGSET, m_thread.GetID(),
                                               &iov, NT_LOONGARCH_LASX);
  }
  }
  llvm_unreachable("NativeRegisterContextFreeBSD_loongarch::WriteRegisterSet");
}

Status NativeRegisterContextFreeBSD_loongarch::ReadRegister(
    const RegisterInfo *reg_info, RegisterValue &reg_value) {
  Status error;

  if (!reg_info)
    return Status::FromErrorString("reg_info NULL");

  const uint32_t reg = reg_info->kinds[lldb::eRegisterKindLLDB];

  if (reg == LLDB_INVALID_REGNUM)
    return Status::FromErrorStringWithFormat(
        "no lldb regnum for %s",
        reg_info->name ? reg_info->name : "<unknown register>");

  const uint32_t set = GetRegisterInfo().GetRegisterSetFromRegisterIndex(reg);
  if (set == LLDB_INVALID_REGNUM)
    return Status::FromErrorStringWithFormat(
        "register %s does not belong to any register set",
        reg_info->name ? reg_info->name : "<unknown register>");

  error = ReadRegisterSet(set);
  if (error.Fail())
    return error;

  assert(reg_info->byte_offset + reg_info->byte_size <= m_reg_data.size());
  reg_value.SetBytes(m_reg_data.data() + reg_info->byte_offset,
                     reg_info->byte_size, endian::InlHostByteOrder());
  return error;
}

Status NativeRegisterContextFreeBSD_loongarch::WriteRegister(
    const RegisterInfo *reg_info, const RegisterValue &reg_value) {
  Status error;

  if (!reg_info)
    return Status::FromErrorString("reg_info NULL");

  const uint32_t reg = reg_info->kinds[lldb::eRegisterKindLLDB];

  if (reg == LLDB_INVALID_REGNUM)
    return Status::FromErrorStringWithFormat(
        "no lldb regnum for %s",
        reg_info->name ? reg_info->name : "<unknown register>");

  const uint32_t set = GetRegisterInfo().GetRegisterSetFromRegisterIndex(reg);
  if (set == LLDB_INVALID_REGNUM)
    return Status::FromErrorStringWithFormat(
        "register %s does not belong to any register set",
        reg_info->name ? reg_info->name : "<unknown register>");

  error = ReadRegisterSet(set);
  if (error.Fail())
    return error;

  assert(reg_info->byte_offset + reg_info->byte_size <= m_reg_data.size());
  ::memcpy(m_reg_data.data() + reg_info->byte_offset, reg_value.GetBytes(),
           reg_info->byte_size);

  return WriteRegisterSet(set);
}

Status NativeRegisterContextFreeBSD_loongarch::ReadAllRegisterValues(
    lldb::WritableDataBufferSP &data_sp) {
  Status error;

  error = ReadRegisterSet(RegisterInfoPOSIX_loongarch64::GPRegSet);
  if (error.Fail())
    return error;

  error = ReadRegisterSet(RegisterInfoPOSIX_loongarch64::FPRegSet);
  if (error.Fail())
    return error;

  error = ReadRegisterSet(RegisterInfoPOSIX_loongarch64::LSXRegSet);
  if (error.Fail()) {
    if (error.GetError() != EINVAL)
      return error;
    ::memset(m_reg_data.data() + kLSXOffset, 0, sizeof(lsxreg));
    error.Clear();
  }

  error = ReadRegisterSet(RegisterInfoPOSIX_loongarch64::LASXRegSet);
  if (error.Fail()) {
    if (error.GetError() != EINVAL)
      return error;
    ::memset(m_reg_data.data() + kLASXOffset, 0, sizeof(lasxreg));
    error.Clear();
  }

  data_sp.reset(new DataBufferHeap(m_reg_data.size(), 0));
  ::memcpy(data_sp->GetBytes(), m_reg_data.data(), m_reg_data.size());

  return error;
}

Status NativeRegisterContextFreeBSD_loongarch::WriteAllRegisterValues(
    const lldb::DataBufferSP &data_sp) {
  Status error;

  if (!data_sp) {
    error = Status::FromErrorStringWithFormat(
        "NativeRegisterContextFreeBSD_loongarch::%s invalid data_sp provided",
        __FUNCTION__);
    return error;
  }

  if (data_sp->GetByteSize() != m_reg_data.size()) {
    error = Status::FromErrorStringWithFormat(
        "NativeRegisterContextFreeBSD_loongarch::%s data_sp contained "
        "mismatched data size, expected %zu, actual %" PRIu64,
        __FUNCTION__, m_reg_data.size(),
        static_cast<uint64_t>(data_sp->GetByteSize()));
    return error;
  }

  const uint8_t *src = data_sp->GetBytes();
  if (src == nullptr) {
    error = Status::FromErrorStringWithFormat(
        "NativeRegisterContextFreeBSD_loongarch::%s "
        "DataBuffer::GetBytes() returned a null pointer",
        __FUNCTION__);
    return error;
  }
  ::memcpy(m_reg_data.data(), src, m_reg_data.size());

  error = WriteRegisterSet(RegisterInfoPOSIX_loongarch64::GPRegSet);
  if (error.Fail())
    return error;

  // Avoid writing all-zero LSX/LASX sets when vector registers were inactive:
  // writing vector regsets enables CSR_EUEN_{LSX,LASX}EN on the target thread
  // and clobbers the aliased scalar FP registers if zeros are written last.
  if (IsNonZero(m_reg_data.data() + kLASXOffset, sizeof(lasxreg))) {
    error = WriteRegisterSet(RegisterInfoPOSIX_loongarch64::LASXRegSet);
    if (error.Fail() && error.GetError() != EINVAL)
      return error;
  } else if (IsNonZero(m_reg_data.data() + kLSXOffset, sizeof(lsxreg))) {
    error = WriteRegisterSet(RegisterInfoPOSIX_loongarch64::LSXRegSet);
    if (error.Fail() && error.GetError() != EINVAL)
      return error;
  }

  return WriteRegisterSet(RegisterInfoPOSIX_loongarch64::FPRegSet);
}

llvm::Error NativeRegisterContextFreeBSD_loongarch::CopyHardwareWatchpointsFrom(
    NativeRegisterContextFreeBSD &source) {
  auto &r_source =
      static_cast<NativeRegisterContextFreeBSD_loongarch &>(source);
  llvm::Error error = r_source.ReadHardwareDebugInfo();
  if (error)
    return error;

  m_dbreg = r_source.m_dbreg;
  m_hbp_regs = r_source.m_hbp_regs;
  m_hwp_regs = r_source.m_hwp_regs;
  m_max_hbp_supported = r_source.m_max_hbp_supported;
  m_max_hwp_supported = r_source.m_max_hwp_supported;
  m_read_dbreg = true;

  // On FreeBSD PT_SETDBREGS writes every watchpoint slot at once.
  return WriteHardwareDebugRegs(eDREGTypeWATCH);
}

llvm::Error NativeRegisterContextFreeBSD_loongarch::ReadHardwareDebugInfo() {
  // Fully stateful: no need to re-read the debug registers once cached.
  if (m_read_dbreg)
    return llvm::Error::success();

  Status res = NativeProcessFreeBSD::PtraceWrapper(PT_GETDBREGS,
                                                   m_thread.GetID(), &m_dbreg);
  if (res.Fail())
    return res.ToError();

  // LoongArch exposes only data watchpoints (DB0..DB7); no code breakpoints.
  m_max_hbp_supported = 0;
  m_max_hwp_supported = m_dbreg.db_nslots;
  assert(m_max_hwp_supported <= m_hwp_regs.size());

  for (uint32_t i = 0; i < m_max_hwp_supported; i++) {
    m_hwp_regs[i].real_addr = m_dbreg.db_slots[i].db_addr;
    m_hwp_regs[i].hit_addr = LLDB_INVALID_ADDRESS;
    m_hwp_regs[i].address = m_dbreg.db_slots[i].db_addr;
    m_hwp_regs[i].control = m_dbreg.db_slots[i].db_ctrl;
  }

  m_read_dbreg = true;
  return llvm::Error::success();
}

llvm::Error
NativeRegisterContextFreeBSD_loongarch::WriteHardwareDebugRegs(DREGType) {
  assert(m_read_dbreg && "dbregs must be read before writing them back");

  for (uint32_t i = 0; i < m_max_hwp_supported; i++) {
    if (WatchpointIsEnabled(i)) {
      m_dbreg.db_slots[i].db_addr = m_hwp_regs[i].address;
      m_dbreg.db_slots[i].db_ctrl = m_hwp_regs[i].control;
    } else {
      m_dbreg.db_slots[i].db_addr = 0;
      m_dbreg.db_slots[i].db_ctrl = 0;
    }
  }

  return NativeProcessFreeBSD::PtraceWrapper(PT_SETDBREGS, m_thread.GetID(),
                                             &m_dbreg)
      .ToError();
}

#endif // defined(__loongarch__)
