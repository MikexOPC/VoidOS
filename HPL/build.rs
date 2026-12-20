use std::env;
use std::io;
use std::path::PathBuf;
use std::process::Command;

const ICON_FILE: &str = "src/icon/hpl.ico";
const RESOURCE_FILE: &str = "src/icon/hpl_icon.rc";

// ====== main ====== //
fn main() -> Result<(), Box<dyn std::error::Error>> {
    println!("cargo::rerun-if-changed={ICON_FILE}");
    println!("cargo::rerun-if-changed={RESOURCE_FILE}");
    for name in ["HPLC_RC", "PATH", "ProgramFiles(x86)"] {
        println!("cargo::rerun-if-env-changed={name}");
    }
    if env::var("CARGO_CFG_TARGET_OS")? != "windows" || env::var("CARGO_CFG_TARGET_ENV")? != "msvc"
    {
        return Ok(());
    }
    let resource =
        PathBuf::from(env::var_os("OUT_DIR").ok_or_else(|| io::Error::other("Missing OUT_DIR"))?)
            .join("hpl_icon.res");
    let status = Command::new(find_resource_compiler()?)
        .args(["/nologo", "/fo"])
        .arg(&resource)
        .arg(RESOURCE_FILE)
        .status()?;
    if !status.success() {
        return Err(io::Error::other("Icon resource compilation failed").into());
    }
    println!("cargo::rustc-link-arg-bin=hplc={}", resource.display());
    Ok(())
}

// ====== find_resource_compiler ====== //
fn find_resource_compiler() -> io::Result<PathBuf> {
    if let Some(path) = env::var_os("HPLC_RC") {
        return Ok(PathBuf::from(path));
    }
    if let Some(paths) = env::var_os("PATH") {
        for directory in env::split_paths(&paths) {
            let candidate = directory.join("rc.exe");
            if candidate.is_file() {
                return Ok(candidate);
            }
        }
    }
    find_sdk_compiler()
}

// ====== find_sdk_compiler ====== //
fn find_sdk_compiler() -> io::Result<PathBuf> {
    let program_files = env::var_os("ProgramFiles(x86)")
        .ok_or_else(|| io::Error::other("Windows SDK unavailable; set HPLC_RC to rc.exe"))?;
    let directory = PathBuf::from(program_files).join("Windows Kits/10/bin");
    let mut versions = std::fs::read_dir(directory)?
        .map(|entry| entry.map(|entry| entry.path()))
        .collect::<io::Result<Vec<_>>>()?;
    versions.sort();
    let architecture = match env::consts::ARCH {
        "aarch64" => "arm64",
        "x86" => "x86",
        _ => "x64",
    };
    for version in versions.into_iter().rev() {
        let candidate = version.join(architecture).join("rc.exe");
        if candidate.is_file() {
            return Ok(candidate);
        }
    }
    Err(io::Error::other(
        "rc.exe not found; install Windows SDK or set HPLC_RC",
    ))
}
