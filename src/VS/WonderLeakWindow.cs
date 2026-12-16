//using Microsoft.VisualStudio;
using Microsoft.VisualStudio.Shell;
using System;
using System.Runtime.InteropServices;

namespace WonderLeakVS
{
    /*public sealed class WindowStatus : IVsWindowFrameNotify3
    {
        public int OnShow(int fShow)
        {
            return Microsoft.VisualStudio.VSConstants.S_OK;
        }

        public int OnMove(int x, int y, int w, int h)
        {
            return Microsoft.VisualStudio.VSConstants.S_OK;
        }

        public int OnSize(int x, int y, int w, int h)
        {
            return Microsoft.VisualStudio.VSConstants.S_OK;
        }

        public int OnDockableChange(int fDockable, int x, int y, int w, int h)
        {
            return Microsoft.VisualStudio.VSConstants.S_OK;
        }

        public int OnClose(ref uint pgrfSaveOptions)
        {
            return Microsoft.VisualStudio.VSConstants.S_OK;
        }
    }*/

    [Guid("ee1d52e9-4099-44d6-b507-e90f137448e0")]
    public class WonderLeakWindow : ToolWindowPane
    {
        public WonderLeakWindow() : base(null)
        {
            this.Caption = EmbeddedWonderLeak.Title;

            this.Content = new WonderLeakWindowControl(this);
        }

        // Called via this.package.FindToolWindow when it creates an instance the first time, or if
        // the IDE previously displayed the tool window, it will create it again next time IDE is run.
        protected override void OnCreate()
        {
            base.OnCreate();

            ThreadHelper.ThrowIfNotOnUIThread();

            EmbeddedWonderLeak.Instance.SpawnGUI(this);
        }

        public override void OnToolWindowCreated()
        {
            base.OnToolWindowCreated();

            /*WindowStatus windowFrameEventsHandler = new WindowStatus();

            ErrorHandler.ThrowOnFailure(
                ((IVsWindowFrame)this.Frame).SetProperty(
                (int)__VSFPROPID.VSFPROPID_ViewHelper,
                (IVsWindowFrameNotify3)windowFrameEventsHandler)
            );*/
        }

        // called by ToolWindow1Control when it resizes.
        public void OnContentResized()
        {
            ThreadHelper.ThrowIfNotOnUIThread();

            var control = this.Content as WonderLeakWindowControl;

            EmbeddedWonderLeak.Instance.ResizeGUI(
                control.panel.ClientSize.Width,
                control.panel.ClientSize.Height
            );
        }
    }
}