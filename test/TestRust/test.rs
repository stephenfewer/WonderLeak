use std::process;
use std::env;

const EXITCODE_SUCCESS: i32 = 0;
const EXITCODE_FAILURE: i32 = -1;

#[inline(never)]
fn testrust_testcase1(verbose: bool)
{
	// [TEST-BEGIN] @name="testrust_testcase1" @type="Windows Heap" @line=none @sz=31337 [TEST-END]
	let _buffer = std::hint::black_box(vec![0_u8; 31337]);
	
	if verbose {
		println!("Hello Rust World");
	}

	// exit early before this function returns and leak the memory
	process::exit(EXITCODE_SUCCESS);
}

fn main()
{
	let mut verbose: bool = false;

	let mut testcase_index: usize = usize::MAX;

	let testcases: Vec<fn(bool)> = vec![testrust_testcase1];

	let mut args = env::args().skip(1);
	while let Some(argument) = args.next()
	{
		if argument == "/count"
		{
			process::exit(testcases.len() as i32);
		}	
		else if argument == "/verbose"
		{
			verbose = true;
		}
		else if argument == "/testcase"
		{
			match args.next().and_then(|value| value.parse::<usize>().ok())
			{
				Some(num) if num > 0 && num <= testcases.len() => testcase_index = num - 1,
				_ => process::exit(EXITCODE_FAILURE),
			}
		}
	}

	if testcase_index != usize::MAX
	{
		testcases[testcase_index](verbose);
	}
	else
	{
		for testcase in &testcases 
		{
			testcase(verbose);
		}
	}

	process::exit(EXITCODE_SUCCESS);
}
