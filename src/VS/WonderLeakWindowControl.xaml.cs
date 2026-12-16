using Microsoft.VisualStudio.Shell;
using System.Windows;
using System.Windows.Controls;

namespace WonderLeakVS
{
    public partial class WonderLeakWindowControl : UserControl
    {
        WonderLeakWindow toolwin = null;

        public WonderLeakWindowControl(WonderLeakWindow _toolwin)
        {
            this.InitializeComponent();

            this.toolwin = _toolwin;
        }

        protected override void OnRenderSizeChanged(SizeChangedInfo info)
        {
            base.OnRenderSizeChanged(info);

            ThreadHelper.ThrowIfNotOnUIThread();

            if (this.toolwin != null)
            {
                this.toolwin.OnContentResized();
            }
        }
    }
}