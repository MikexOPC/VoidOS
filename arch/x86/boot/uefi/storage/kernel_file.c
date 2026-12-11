#include "kernel_file.h"
#include "elf/load.h"
#include "console/log.h"
#include "handoff/segments.h"
#include "kernel_buffer.h"

extern UINT32 boot_sha256_compute(const UINT8 *data, UINT64 len, UINT8 *out_digest);
extern UINT32 boot_sha256_verify_manifest(const UINT8 *computed_digest, const UINT8 *manifest, UINT64 manifest_len);
extern UINT32 boot_cfg_parse(const UINT8 *cfg, UINT64 cfg_len, UINT16 *profile_out, UINT16 *max_weight_out);

static EFI_GUID file_info_guid = {
    0x09576e92, 0x6d3f, 0x11d2, {0x8e, 0x39, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b}
};
static CHAR16 kernel_path[] = L"\\EFI\\BOOT\\kernel.elf";
static CHAR16 manifest_path[] = L"\\EFI\\BOOT\\kernel.sha256";
static CHAR16 boot_cfg_path[] = L"\\EFI\\BOOT\\boot.cfg";

typedef struct {
    UINT64 Size;
    UINT64 FileSize;
    UINT64 PhysicalSize;
    UINT8 TimeFields[48];
    UINT64 Attribute;
} EFI_FILE_INFO_PREFIX;
typedef char check_file_info_size[(sizeof(EFI_FILE_INFO_PREFIX) == 80) ? 1 : -1];

// ====== dimensione file prima delle allocazioni ====== //

static EFI_STATUS kernel_size(EFI_FILE_PREFIX *file, UINTN *file_size)
{
    union {
        EFI_FILE_INFO_PREFIX prefix;
        UINT8 bytes[512];
    } info;
    UINTN size = sizeof(info);
    UINTN index;
    int terminated = 0;
    EFI_STATUS status;
    if (!file->GetInfo)
        return EFI_UNSUPPORTED;
    status = file->GetInfo(file, &file_info_guid, &size, &info);
    if (status == EFI_BUFFER_TOO_SMALL)
        return EFI_LOAD_ERROR;
    if (status != EFI_SUCCESS)
        return status;
    if (size < 82 || size > sizeof(info) || info.prefix.Size < 82 || info.prefix.Size > size ||
        (info.prefix.Size & 1) || (info.prefix.Attribute & 16))
        return EFI_LOAD_ERROR;
    for (index = 80; index + 1 < info.prefix.Size; index += 2)
        if (!info.bytes[index] && !info.bytes[index + 1]) {
            terminated = 1;
            break;
        }
    if (!terminated || info.prefix.FileSize < 64 || info.prefix.FileSize > ELF_MAX_FILE_BYTES)
        return EFI_LOAD_ERROR;
    *file_size = (UINTN)info.prefix.FileSize;
    return EFI_SUCCESS;
}

// ====== lettura completa con richieste limitate ====== //

static EFI_STATUS read_kernel(EFI_FILE_PREFIX *file, UINT8 *buffer, UINTN size)
{
    UINTN used = 0;
    UINTN requested, count;
    UINT8 extra;
    EFI_STATUS status;
    while (used < size) {
        requested = size - used;
        if (requested > 64 * 1024)
            requested = 64 * 1024;
        count = requested;
        status = file->Read(file, &count, buffer + used);
        if (status != EFI_SUCCESS)
            return status;
        if (!count || count > requested)
            return EFI_LOAD_ERROR;
        used += count;
    }
    count = 1;
    status = file->Read(file, &count, &extra);
    if (status != EFI_SUCCESS)
        return status;
    return count == 0 ? EFI_SUCCESS : EFI_LOAD_ERROR;
}

// ====== verifica kernel con rilascio delle risorse ====== //

EFI_STATUS boot_load_kernel(EFI_HANDLE image, EFI_SYSTEM_TABLE *table, KERNEL_FILE_REPORT *report, BOOT_KERNEL_IMAGE *kernel)
{
    EFI_BOOT_SERVICES_PREFIX *services;
    EFI_FILE_PREFIX *root = 0;
    EFI_FILE_PREFIX *file = 0;
    void *allocated = 0;
    UINTN size = 0;
    EFI_STATUS status, cleanup_status;

    if (!report)
        return EFI_INVALID_PARAMETER;
    report->FileBytes = 0;
    report->Validation = ELF_BAD_ARGUMENT;
    report->Plan.Entry = 0;
    report->Plan.TotalMemoryBytes = 0;
    report->Plan.SegmentCount = 0;
    if (!image || !table || !kernel || kernel->Pages.Count || kernel->Pages.AllocatedBytes ||
        kernel->Description.Signature || kernel->FileBuffer || kernel->FileBufferBytes)
        return EFI_INVALID_PARAMETER;
    services = (EFI_BOOT_SERVICES_PREFIX *)table->BootServices;
    if (!services || services->Hdr.HeaderSize < sizeof(*services) ||
        !services->AllocatePool || !services->FreePool)
        return EFI_UNSUPPORTED;
    status = boot_open_volume(image, table, &root);
    if (status != EFI_SUCCESS)
        return status;
    if (!root->Open) {
        status = EFI_UNSUPPORTED;
        goto cleanup;
    }
    status = root->Open(root, &file, kernel_path, 1, 0);
    if (status != EFI_SUCCESS) {
        file = 0;
        goto cleanup;
    }
    if (!file || !file->Close || !file->Read) {
        status = EFI_UNSUPPORTED;
        goto cleanup;
    }
    status = kernel_size(file, &size);
    if (status != EFI_SUCCESS)
        goto cleanup;
    report->FileBytes = size;
    status = services->AllocatePool(2, size, &allocated);
    if (status != EFI_SUCCESS)
        goto cleanup;
    status = boot_adopt_kernel_file_buffer(table, root, file, report, kernel, allocated, size);
    if (status != EFI_SUCCESS) goto cleanup;
    status = read_kernel(file, (UINT8 *)kernel->FileBuffer, size);
    if (status != EFI_SUCCESS)
        goto cleanup;
    if (!boot_sha256_compute((const UINT8 *)kernel->FileBuffer, (UINT64)size, report->Sha256)) {
        status = EFI_LOAD_ERROR;
        goto cleanup;
    }
    report->Validation = elf_validate((const UINT8 *)kernel->FileBuffer, size, &report->Plan);
    if (report->Validation != ELF_VALID) {
        status = EFI_LOAD_ERROR;
        goto cleanup;
    }
    status = boot_section(table->ConOut, L"preparazione segmenti ELF");
    if (status != EFI_SUCCESS)
        goto cleanup;
    status = elf_stage_segments(services, (const UINT8 *)kernel->FileBuffer, size, &kernel->Pages);
    if (status == EFI_SUCCESS)
        status = boot_describe_segments(&report->Plan, &kernel->Pages, &kernel->Description);
    if (status == EFI_SUCCESS)
        status = boot_log(table->ConOut, BOOT_OK,
            L"Segmenti copiati e BSS azzerata; pagine conservate.");
    else
        boot_log(table->ConOut, BOOT_FAIL, L"preparazione o rilascio segmenti falliti.");

    // ====== conserva il primo errore ====== //

cleanup:
    cleanup_status = boot_release_kernel_file_buffer(services, kernel);
    if (status == EFI_SUCCESS) status = cleanup_status;
    if (file && file->Close) {
        cleanup_status = file->Close(file);
        if (status == EFI_SUCCESS)
            status = cleanup_status;
    }
    cleanup_status = root->Close(root);
    if (status == EFI_SUCCESS)
        status = cleanup_status;
    if (status != EFI_SUCCESS) {
        kernel->Description.Signature = 0;
        report->Plan.Entry = 0;
        report->Plan.TotalMemoryBytes = 0;
        report->Plan.SegmentCount = 0;
    }
    return status;
}

// ====== prova di compatibilita con rilascio immediato ====== //

EFI_STATUS boot_validate_kernel(EFI_HANDLE image, EFI_SYSTEM_TABLE *table, KERNEL_FILE_REPORT *report,
                                BOOT_KERNEL_IMAGE *owner)
{
    EFI_STATUS status, cleanup;
    if (!owner || owner->Pages.Count || owner->Pages.AllocatedBytes || owner->Description.Signature ||
        owner->FileBuffer || owner->FileBufferBytes) return EFI_INVALID_PARAMETER;
    status = boot_load_kernel(image, table, report, owner);
    cleanup = boot_release_kernel(table ? (EFI_BOOT_SERVICES_PREFIX *)table->BootServices : 0, owner);
    if (status == EFI_SUCCESS)
        status = cleanup;
    if (status != EFI_SUCCESS && report) {
        report->Plan.Entry = report->Plan.TotalMemoryBytes = 0;
        report->Plan.SegmentCount = 0;
    }
    return status;
}

// ====== read_small_esp_file_private ======

static EFI_STATUS read_small_esp_file_private(
    EFI_HANDLE image,
    EFI_SYSTEM_TABLE *table,
    CHAR16 *path,
    UINT8 *buffer,
    UINTN capacity,
    UINTN *length_out
)
{
    EFI_FILE_PREFIX *root = 0;
    EFI_FILE_PREFIX *file = 0;
    EFI_STATUS status, close_status;
    UINTN used = 0;

    if (!length_out || !buffer || !capacity) {
        return EFI_INVALID_PARAMETER;
    }
    *length_out = 0;
    status = boot_open_volume(image, table, &root);
    if (status != EFI_SUCCESS) {
        return status;
    }
    if (!root->Open) {
        (void)root->Close(root);
        return EFI_UNSUPPORTED;
    }
    status = root->Open(root, &file, path, 1, 0);
    if (status != EFI_SUCCESS) {
        (void)root->Close(root);
        return status;
    }
    if (!file || !file->Read || !file->Close) {
        if (file && file->Close) {
            (void)file->Close(file);
        }
        (void)root->Close(root);
        return EFI_UNSUPPORTED;
    }
    while (used < capacity) {
        UINTN count = capacity - used;
        status = file->Read(file, &count, buffer + used);
        if (status != EFI_SUCCESS) {
            break;
        }
        if (count > capacity - used) {
            status = EFI_DEVICE_ERROR;
            break;
        }
        if (count == 0) {
            break;
        }
        used += count;
    }
    close_status = file->Close(file);
    if (status == EFI_SUCCESS) {
        status = close_status;
    }
    close_status = root->Close(root);
    if (status == EFI_SUCCESS) {
        status = close_status;
    }
    if (status == EFI_SUCCESS) {
        *length_out = used;
    }
    return status;
}

// ====== boot_verify_kernel_manifest ======

EFI_STATUS boot_verify_kernel_manifest(EFI_HANDLE image, EFI_SYSTEM_TABLE *table, const UINT8 computed_sha256[32])
{
    UINT8 manifest[256];
    UINTN len = 0;
    EFI_STATUS status;
    if (!image || !table || !computed_sha256) {
        return EFI_INVALID_PARAMETER;
    }
    status = read_small_esp_file_private(image, table, manifest_path, manifest, sizeof(manifest), &len);
    if (status == EFI_NOT_FOUND) {
        return boot_log(table->ConOut, BOOT_WARN, L"KERNEL_SHA256_ABSENT");
    }
    if (status != EFI_SUCCESS) {
        (void)boot_log(table->ConOut, BOOT_FAIL, L"KERNEL_SHA256_READ_FAILED");
        return status;
    }
    if (!boot_sha256_verify_manifest(computed_sha256, manifest, (UINT64)len)) {
        (void)boot_log(table->ConOut, BOOT_FAIL, L"KERNEL_SHA256_MISMATCH");
        return EFI_LOAD_ERROR;
    }
    return boot_log(table->ConOut, BOOT_OK, L"KERNEL_SHA256_VERIFIED");
}

// ====== boot_read_config ======

EFI_STATUS boot_read_config(EFI_HANDLE image, EFI_SYSTEM_TABLE *table, UINT16 *profile_out, UINT16 *max_weight_out)
{
    UINT8 cfg[1024];
    UINTN len = 0;
    EFI_STATUS status;
    if (!image || !table || !profile_out || !max_weight_out) {
        return EFI_INVALID_PARAMETER;
    }
    *profile_out = 1U;
    *max_weight_out = 4U;
    status = read_small_esp_file_private(image, table, boot_cfg_path, cfg, sizeof(cfg), &len);
    if (status == EFI_NOT_FOUND) {
        return boot_log(table->ConOut, BOOT_INFO, L"BOOT_CFG_DEFAULT_ORDINARY");
    }
    if (status != EFI_SUCCESS) {
        *profile_out = 2U;
        *max_weight_out = 2U;
        return boot_log(table->ConOut, BOOT_WARN, L"BOOT_CFG_CORRUPT_SAFE_FALLBACK");
    }
    if (!boot_cfg_parse(cfg, (UINT64)len, profile_out, max_weight_out)) {
        *profile_out = 2U;
        *max_weight_out = 2U;
        return boot_log(table->ConOut, BOOT_WARN, L"BOOT_CFG_CORRUPT_SAFE_FALLBACK");
    }
    return boot_log(
        table->ConOut,
        BOOT_OK,
        (*profile_out == 2U) ? L"BOOT_CFG_SAFE_MODE" : L"BOOT_CFG_ORDINARY_MODE"
    );
}
