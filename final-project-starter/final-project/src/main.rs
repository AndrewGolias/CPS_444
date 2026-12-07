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
    // common operations
    let bytes = io::copy(input, output)?;

    // check for errors flushing buffered output
    output.flush()?;

    Ok(bytes)
}

/*  helper function for transfer/copy operations    */
fn copy_to(input: &mut impl Read, destination: &Path) -> io::Result<()> {
    if destination == Path::new("-") {
        let mut out = io::stdout().lock();
        transfer(input, &mut out)?;
    } else {
        let mut file = OpenOptions::new()
            .write(true)
            .create_new(true)
            .open(destination)?;
        transfer(input, &mut file)?;
    }
    Ok(())
}

fn copy(source: &Path, destination: &Path) -> io::Result<()> {
    if source == Path::new("-") {
        let mut stdin = io::stdin().lock();
        return copy_to(&mut stdin, destination);
    } else {
        let mut file = File::open(source)?;
        return copy_to(&mut file, destination);
    }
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
        let data = b"A\0B\xff\n";
        let mut input = &data[..];
        let mut output: Vec<u8> = Vec::new();
        let count = transfer(&mut input, &mut output).unwrap();

        assert_eq!(count, data.len() as u64);
        assert_eq!(output, data);
    }
}
