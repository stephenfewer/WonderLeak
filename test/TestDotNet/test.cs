using System;
using System.Runtime.InteropServices;

// XXX: We build this as 'CPU Any' but prefer 32bit, so we end up JITTing x86 code in an x86 process.

// XXX: We can only perform native stack traces, not managed.

// XXX: We only suport profiling native allocations.

// XXX: Our code if JITted, and whilke we support resolving JIT method names, we dont yet
// resolve source file:line so we cannot do the tests below.

namespace TestDotNet
{
    class test
    {
        static int EXITCODE_SUCCESS = 0;
        static int EXITCODE_FAILURE = -1;
        static bool verbose = false;

        static void DotNet_Foo(int sz)
        {
            // [XXX-TEST-BEGIN] @name="DotNet_Foo" @type=WinHeap @line=+1 @sz=31337 [TEST-END]
            Marshal.AllocCoTaskMem(sz);
        }

        static bool DotNet_Testcase1()
        {
            DotNet_Foo(31337);

            // [XXX-TEST-BEGIN] @name="DotNet_Testcase1" @type=WinHeap @line=+1 @sz=31338 [TEST-END]
            IntPtr ptr = Marshal.AllocHGlobal(31338);
            if (ptr == IntPtr.Zero)
            {
                return false;
            }

            if (verbose)
            {
                Console.WriteLine("Hello from TestDotNet (test.cs)!");
            }

            return true;
        }

        static int Main(string[] args)
        {
            for (int idx = 0; idx < args.Length; ++idx)
            {
                string arg = args[idx];
                if (arg == "/count")
                {
                    return 1;
                }
                else if (arg == "/verbose")
                {
                    verbose = true;
                }
                else if (arg == "/testcase")
                {
                    int testcase;
                    if (++idx == args.Length || !Int32.TryParse(args[idx], out testcase) || testcase != 1)
                    {
                        return EXITCODE_FAILURE;
                    }
                }
            }

            return DotNet_Testcase1() ? EXITCODE_SUCCESS : EXITCODE_FAILURE;
        }
    }
}
