#ifndef OS_KERNEL_FILE_H
#define OS_KERNEL_FILE_H
#include "file_protocol.h"
#include "elf/validate.h"
#include "kernel_image.h"

// ====== report della verifica kernel ====== //

typedef struct {
    UINT64 FileBytes;
    ELF_VALIDATION_RESULT Validation;
    ELF_LOAD_PLAN Plan;
    UINT8 Sha256[32];
} KERNEL_FILE_REPORT;

EFI_STATUS boot_validate_kernel(EFI_HANDLE image, EFI_SYSTEM_TABLE *table, KERNEL_FILE_REPORT *report,
                                BOOT_KERNEL_IMAGE *owner);
EFI_STATUS boot_load_kernel(EFI_HANDLE image, EFI_SYSTEM_TABLE *table, KERNEL_FILE_REPORT *report, BOOT_KERNEL_IMAGE *kernel);
EFI_STATUS boot_verify_kernel_manifest(EFI_HANDLE image, EFI_SYSTEM_TABLE *table, const UINT8 computed_sha256[32]);
EFI_STATUS boot_read_config(EFI_HANDLE image, EFI_SYSTEM_TABLE *table, UINT16 *profile_out, UINT16 *max_weight_out);
#endif
