using Microsoft.VisualStudio.Shell;
using System;
using System.Runtime.InteropServices;
using System.Threading;
using Task = System.Threading.Tasks.Task;

namespace WonderLeakVS
{
    [PackageRegistration(UseManagedResourcesOnly = true, AllowsBackgroundLoading = true)]
    [Guid(WonderLeakVSPackage.PackageGuidString)]
    [ProvideMenuResource("Menus.ctmenu", 1)]
    [ProvideToolWindow(typeof(WonderLeakWindow))]
    public sealed class WonderLeakVSPackage : AsyncPackage
    {
        public const string PackageGuidString = "0760f889-35dc-4d60-b6eb-bfdaf9936fff";

        #region Package Members

        protected override async Task InitializeAsync(CancellationToken cancellationToken, IProgress<ServiceProgressData> progress)
        {
            // When initialized asynchronously, the current thread may be a background thread at this point.
            // Do any initialization that requires the UI thread after switching to the UI thread.
            await this.JoinableTaskFactory.SwitchToMainThreadAsync(cancellationToken);

            EmbeddedWonderLeak.Instance.package = this;
            await Commands.InitializeAsync(this);
        }

        #endregion

        protected override void Dispose(bool disposing)
        {
            try
            {
                if (disposing)
                {
                    EmbeddedWonderLeak.Instance.Cleanup();
                }
            }
            finally
            {
                base.Dispose(disposing);
            }
        }

        protected override int QueryClose(out bool canClose)
        {
            int result = base.QueryClose(out canClose);
            if (result >= 0 && canClose)
            {
                canClose = EmbeddedWonderLeak.Instance.OnClose();
            }
            return result;
        }
    }
}
