use std::env;
use std::ffi::OsStr;
use std::fs::{self, File, OpenOptions};
use std::io::{self, Read, Write};
use std::path::Path;
use std::process::ExitCode;

fn info(path: &Path) -> io::Result<()> {
    // obtain metadata
    let meta = fs::symlink_metadata(path)?;

    // determine label
    let kind = if meta.file_type().is_symlink() {
        "symlink"
    } else if meta.file_type().is_file() {
        "regular"
    } else if meta.file_type().is_dir() {
        "directory"
    } else {
        "other"
    };

    // print metadata file type and size
    println!("path={}", path.display());
    println!("type={}", kind);
    println!("size={}", meta.len());
    Ok(())
}

fn transfer(input: &mut impl Read, output: &mut impl Write) -> io::Result<u64> {
    // Tutorial p. 5.
    // TODO 2: copy bytes, flush the output, and return the byte count.
    let _ = (input, output);
    Err(io::Error::other("transfer not implemented"))
}

fn copy(source: &Path, destination: &Path) -> io::Result<()> {
    // Tutorial p. 7: implement TODO 4 helper before TODO 3.
    // TODO 3: open the input first; support '-' as stdin.
    // TODO 4: select stdout or exclusively create a destination file.
    let _ = (source, destination);
    Err(io::Error::other("copy not implemented"))
}

fn main() -> ExitCode {
    let args: Vec<_> = env::args_os().skip(1).collect();
    let result = match args.as_slice() {
        [command, path] if command == OsStr::new("info") => info(Path::new(path)),
        [command, source, destination] if command == OsStr::new("copy") => {
            copy(Path::new(source), Path::new(destination))
        }
        _ => {
            eprintln!("usage: filetool-rs info PATH | copy SOURCE DEST");
            return ExitCode::from(2);
        }
    };
    match result {
        Ok(()) => ExitCode::SUCCESS,
        Err(error) => {
            eprintln!("filetool-rs: {error}");
            ExitCode::FAILURE
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn binary_transfer() {
        // Tutorial p. 6: complete this before TODOs 3-4.
        // TODO 5: replace the placeholder with a test of transfer.
        assert!(false, "test not implemented");
    }
}
