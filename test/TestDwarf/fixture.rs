#![no_main]
#![no_std]

#[panic_handler]
fn panic(_: &core::panic::PanicInfo<'_>) -> !
{
	loop {}
}

#[no_mangle]
#[inline(never)]
pub extern "C" fn dwarf_fixture_add(left: i32, right: i32) -> i32
{
	let total = left + right;
	total
}

#[no_mangle]
#[inline(never)]
pub extern "C" fn dwarf_fixture_branch(value: i32) -> i32
{
	if value > 10
	{
		value - 1
	}
	else
	{
		value + 1
	}
}

#[no_mangle]
pub extern "C" fn mainCRTStartup() -> !
{
	loop {}
}
