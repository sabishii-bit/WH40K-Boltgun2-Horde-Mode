use std::{panic, slice};

/// Decode one complete PAK or IoStore block. The archive supplies its exact
/// output size. lztans returns the amount of *input* consumed on success.
///
/// # Safety
/// The caller must supply non-overlapping, live buffers, initialized for their
/// stated lengths, with exclusive write access to the output during the call.
#[no_mangle]
pub unsafe extern "C" fn boltgun_decode_block(
    src: *const u8,
    src_size: usize,
    dst: *mut u8,
    dst_size: usize,
) -> bool {
    if src.is_null() || dst.is_null() || src_size == 0 || dst_size == 0
        || src_size > isize::MAX as usize || dst_size > isize::MAX as usize
    {
        return false;
    }
    panic::catch_unwind(|| {
        // SAFETY: the only caller passes separate C++ spans of initialized bytes.
        let input = unsafe { slice::from_raw_parts(src, src_size) };
        let output = unsafe { slice::from_raw_parts_mut(dst, dst_size) };
        matches!(lztans::decode(input, output), Ok(n) if n == input.len())
    })
    .unwrap_or(false)
}
