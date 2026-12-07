//===-- RegisterContextPOSIXCore_loongarch64.cpp --------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "RegisterContextPOSIXCore_loongarch64.h"

#include "lldb/Utility/DataBufferHeap.h"

#include <cstdint>
#include <cstring>

using namespace lldb_private;

std::unique_ptr<RegisterContextCorePOSIX_loongarch64>
RegisterContextCorePOSIX_loongarch64::Create(Thread &thread,
                                             const ArchSpec &arch,
                                             const DataExtractor &gpregset,
                                             llvm::ArrayRef<CoreNote> notes) {
  return std::unique_ptr<RegisterContextCorePOSIX_loongarch64>(
      new RegisterContextCorePOSIX_loongarch64(
          thread,
          std::make_unique<RegisterInfoPOSIX_loongarch64>(arch, Flags()),
          gpregset, notes));
}

RegisterContextCorePOSIX_loongarch64::RegisterContextCorePOSIX_loongarch64(
    Thread &thread,
    std::unique_ptr<RegisterInfoPOSIX_loongarch64> register_info,
    const DataExtractor &gpregset, llvm::ArrayRef<CoreNote> notes)
    : RegisterContextPOSIX_loongarch64(thread, std::move(register_info)) {
  ArchSpec arch = m_register_info_up->GetTargetArchitecture();

  // FreeBSD NT_PRSTATUS stores struct reg (32 GPRs + era + prmd, 272 bytes)
  // rather than LLDB's RegisterInfoPOSIX_loongarch64::GPR (360 bytes, with
  // orig_a0 before csr_era).  Translate it so ReadRegister uses the common
  // offsets.
  if (arch.GetTriple().isOSFreeBSD() &&
      gpregset.GetByteSize() == 34 * sizeof(uint64_t)) {
    auto gpr_buf = std::make_shared<DataBufferHeap>(GetGPRSize(), 0);
    auto *gpr =
        reinterpret_cast<RegisterInfoPOSIX_loongarch64::GPR *>(
            gpr_buf->GetBytes());
    const uint8_t *raw = gpregset.GetDataStart();
    ::memcpy(gpr->gpr, raw, sizeof(gpr->gpr));
    ::memcpy(&gpr->csr_era, raw + 32 * sizeof(uint64_t), sizeof(gpr->csr_era));
    m_gpr.SetData(gpr_buf);
  } else {
    m_gpr.SetData(std::make_shared<DataBufferHeap>(gpregset.GetDataStart(),
                                                   gpregset.GetByteSize()));
  }
  m_gpr.SetByteOrder(gpregset.GetByteOrder());

  DataExtractor fpregset = getRegset(notes, arch.GetTriple(), FPR_Desc);
  m_fpr.SetData(std::make_shared<DataBufferHeap>(fpregset.GetDataStart(),
                                                 fpregset.GetByteSize()));
  m_fpr.SetByteOrder(fpregset.GetByteOrder());

  DataExtractor lsxregset =
      getRegset(notes, arch.GetTriple(), LOONGARCH_LSX_Desc);
  m_lsx.SetData(std::make_shared<DataBufferHeap>(lsxregset.GetDataStart(),
                                                 lsxregset.GetByteSize()));
  m_lsx.SetByteOrder(lsxregset.GetByteOrder());

  DataExtractor lasxregset =
      getRegset(notes, arch.GetTriple(), LOONGARCH_LASX_Desc);
  m_lasx.SetData(std::make_shared<DataBufferHeap>(lasxregset.GetDataStart(),
                                                  lasxregset.GetByteSize()));
  m_lasx.SetByteOrder(lasxregset.GetByteOrder());
}

RegisterContextCorePOSIX_loongarch64::~RegisterContextCorePOSIX_loongarch64() =
    default;

bool RegisterContextCorePOSIX_loongarch64::ReadGPR() { return true; }

bool RegisterContextCorePOSIX_loongarch64::ReadFPR() { return true; }

bool RegisterContextCorePOSIX_loongarch64::WriteGPR() {
  assert(false && "Writing registers is not allowed for core dumps");
  return false;
}

bool RegisterContextCorePOSIX_loongarch64::WriteFPR() {
  assert(false && "Writing registers is not allowed for core dumps");
  return false;
}

bool RegisterContextCorePOSIX_loongarch64::ReadRegister(
    const RegisterInfo *reg_info, RegisterValue &value) {
  const uint8_t *src = nullptr;
  size_t src_size = 0;
  lldb::offset_t offset = reg_info->byte_offset;
  const uint32_t reg = reg_info->kinds[lldb::eRegisterKindLLDB];

  if (IsGPR(reg)) {
    src = m_gpr.GetDataStart();
    src_size = m_gpr.GetByteSize();
  } else if (IsFPR(reg)) {
    src = m_fpr.GetDataStart();
    src_size = m_fpr.GetByteSize();
    offset -= GetGPRSize();
  } else if (IsLSX(reg)) {
    src = m_lsx.GetDataStart();
    src_size = m_lsx.GetByteSize();
    offset -= GetGPRSize() + GetFPRSize();
  } else if (IsLASX(reg)) {
    src = m_lasx.GetDataStart();
    src_size = m_lasx.GetByteSize();
    offset -= GetGPRSize() + GetFPRSize() +
              sizeof(RegisterInfoPOSIX_loongarch64::LSX);
  } else {
    return false;
  }

  if (src == nullptr || offset + reg_info->byte_size > src_size)
    return false;

  Status error;
  value.SetFromMemoryData(*reg_info, src + offset, reg_info->byte_size,
                          lldb::eByteOrderLittle, error);
  return error.Success();
}

bool RegisterContextCorePOSIX_loongarch64::WriteRegister(
    const RegisterInfo *reg_info, const RegisterValue &value) {
  return false;
}
