using Microsoft.VisualStudio.Shell;
using Microsoft.VisualStudio.Shell.Interop;
using System;
using System.ComponentModel.Design;
using Task = System.Threading.Tasks.Task;

namespace WonderLeakVS
{
    internal sealed class Commands
    {
        public const int CommandId_NewSession = 5000;
        public const int CommandId_NewSessionNoBuild = 5001;
        public const int CommandId_ShowWonderLeak1 = 5002;
        public const int CommandId_ShowWonderLeak2 = 5003;
        public const int CommandId_Settings = 5004;
        public const int CommandId_FileOpen = 5005;
        public const int CommandId_FileSave = 5006;
        public const int CommandId_FileSaveAs = 5007;
        public const int CommandId_Help = 5008;
        public const int CommandId_About = 5009;

        public static readonly Guid CommandSet = new Guid("23273f6c-6c9e-4cf1-bb8d-707fd06c21ce");

        public static readonly string GuidCPP = "{8BC9CEB8-8B4A-11D0-8D11-00A0C91BC942}";

        private readonly AsyncPackage package;

        private Commands(AsyncPackage package, OleMenuCommandService commandService)
        {
            this.package = package ?? throw new ArgumentNullException(nameof(package));

            commandService = commandService ?? throw new ArgumentNullException(nameof(commandService));

            commandService.AddCommand(new MenuCommand(this.Execute, new CommandID(CommandSet, CommandId_ShowWonderLeak1)));
            commandService.AddCommand(new MenuCommand(this.Execute, new CommandID(CommandSet, CommandId_ShowWonderLeak2)));
            commandService.AddCommand(new MenuCommand(this.Execute, new CommandID(CommandSet, CommandId_NewSession)));
            commandService.AddCommand(new MenuCommand(this.Execute, new CommandID(CommandSet, CommandId_NewSessionNoBuild)));
            commandService.AddCommand(new MenuCommand(this.Execute, new CommandID(CommandSet, CommandId_Settings)));
            commandService.AddCommand(new MenuCommand(this.Execute, new CommandID(CommandSet, CommandId_FileOpen)));
            commandService.AddCommand(new MenuCommand(this.Execute, new CommandID(CommandSet, CommandId_FileSave)));
            commandService.AddCommand(new MenuCommand(this.Execute, new CommandID(CommandSet, CommandId_FileSaveAs)));
            commandService.AddCommand(new MenuCommand(this.Execute, new CommandID(CommandSet, CommandId_Help)));
            commandService.AddCommand(new MenuCommand(this.Execute, new CommandID(CommandSet, CommandId_About)));
        }

        public static Commands Instance
        {
            get;
            private set;
        }

        private Microsoft.VisualStudio.Shell.IAsyncServiceProvider ServiceProvider
        {
            get
            {
                return this.package;
            }
        }

        public static async Task InitializeAsync(AsyncPackage package)
        {
            await ThreadHelper.JoinableTaskFactory.SwitchToMainThreadAsync(package.DisposalToken);

            OleMenuCommandService commandService = await package.GetServiceAsync(typeof(IMenuCommandService)) as OleMenuCommandService;

            Instance = new Commands(package, commandService);
        }

        private void Execute(object sender, EventArgs e)
        {
            ThreadHelper.ThrowIfNotOnUIThread();

            if (!(sender is MenuCommand menu_command))
            {
                return;
            }

            switch (menu_command.CommandID.ID)
            {
                case CommandId_FileOpen:
                    EmbeddedWonderLeak.Instance.Open();
                    Command_ShowWonderLeak();
                    break;
                case CommandId_FileSave:
                    EmbeddedWonderLeak.Instance.Save();
                    break;
                case CommandId_FileSaveAs:
                    EmbeddedWonderLeak.Instance.SaveAs();
                    break;
                case CommandId_Help:
                    EmbeddedWonderLeak.Instance.Help();
                    break;
                case CommandId_About:
                    Command_ShowWonderLeak(); 
                    EmbeddedWonderLeak.Instance.About();
                    break;
                case CommandId_ShowWonderLeak1:
                case CommandId_ShowWonderLeak2:
                    Command_ShowWonderLeak();
                    break;
                case CommandId_NewSession:
                    Command_Build();
                    Command_ShowWonderLeak();
                    Command_NewSession();
                    break;
                case CommandId_NewSessionNoBuild:
                    Command_ShowWonderLeak();
                    Command_NewSession();
                    break;
                case CommandId_Settings:
                    Command_ShowWonderLeak(); 
                    EmbeddedWonderLeak.Instance.Settings();
                    break;
                default:
                    break;
            }
        }

        private void Command_ShowWonderLeak()
        {
            ThreadHelper.ThrowIfNotOnUIThread();

            // Get the instance number 0 of this tool window. This window is single instance so this instance
            // is actually the only one.
            // The last flag is set to true so that if the tool window does not exists it will be created.
            ToolWindowPane window = this.package.FindToolWindow(typeof(WonderLeakWindow), 0, true);

            if ((null == window) || (null == window.Frame))
            {
                throw new NotSupportedException("Cannot create tool window");
            }

            IVsWindowFrame windowFrame = (IVsWindowFrame)window.Frame;

            Microsoft.VisualStudio.ErrorHandler.ThrowOnFailure(windowFrame.Show());
        }

        private void Command_Build()
        {
            ThreadHelper.ThrowIfNotOnUIThread();

            try
            {
                var dte = Package.GetGlobalService(typeof(EnvDTE.DTE)) as EnvDTE80.DTE2;

                // Causes the active solution configuration to begin building.
                dte.Solution.SolutionBuild.Build(true);
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"WonderLeakVS: Command_Build failed: {ex.Message}");
            }
        }

        private void Command_NewSession()
        {
            ThreadHelper.ThrowIfNotOnUIThread();

            try
            {
                var dte = Package.GetGlobalService(typeof(EnvDTE.DTE)) as EnvDTE80.DTE2;

                var startup_proj = dte.Solution.Properties.Item("StartupProject").Value;
   
                for (int i = 1; i <= dte.Solution.Projects.Count; i++)
                {
                    var project = dte.Solution.Projects.Item(i);

                    if (project.Name == (string)startup_proj)
                    {
                        string target = "";
                        string arguments = "";
                        string directory = "";
                        string environment = "";

                        if (project.Kind == Commands.GuidCPP)
                        {
                            var vc_project = (dynamic)project.Object;

                            // https://docs.microsoft.com/en-us/dotnet/api/microsoft.visualstudio.vcprojectengine.vcdebugsettings?view=visualstudiosdk-2019
                            var vc_config = vc_project.ActiveConfiguration;

                            var vc_debug_settings = vc_config.DebugSettings;

                            if (vc_debug_settings.DebuggerFlavor.ToString() == "eLocalDebugger")
                            {
                                if (vc_debug_settings.Command.Length == 0)
                                {
                                    target = vc_config.Evaluate("$(TargetPath)");
                                }
                                else
                                {
                                    target = vc_config.Evaluate(vc_debug_settings.Command);
                                }

                                arguments = vc_config.Evaluate(vc_debug_settings.CommandArguments);

                                directory = vc_config.Evaluate(vc_debug_settings.WorkingDirectory);

                                environment = vc_config.Evaluate(vc_debug_settings.Environment);
                            }
                        }
                        else
                        {
                            var config = project.ConfigurationManager.ActiveConfiguration;

                            EnvDTE.Properties properties = config.Properties;

                            foreach (EnvDTE.Property prop in properties)
                            {
                                if (prop == null)
                                {
                                    continue;
                                }

                                if (target.Length == 0 && (prop.Name == "StartProgram" || prop.Name == "Command"))
                                {
                                    target = prop.Value as string ?? "";
                                }
                                else if (arguments.Length == 0 && (prop.Name == "StartArguments" || prop.Name == "CommandArguments" || prop.Name == "CommandLineArguments"))
                                {
                                    arguments = prop.Value as string ?? "";
                                }
                                else if (directory.Length == 0 && (prop.Name == "StartWorkingDirectory" || prop.Name == "WorkingDirectory"))
                                {
                                    directory = prop.Value as string ?? "";
                                }
                                else if (environment.Length == 0 && (prop.Name == "Environment"))
                                {
                                    environment = prop.Value as string ?? "";
                                }
                            }
                        }

                        EmbeddedWonderLeak.Instance.NewSessionCustom(target, arguments, directory, environment);

                        return;
                    }
                }
            }
            catch (Exception ex)
            {
                System.Diagnostics.Debug.WriteLine($"WonderLeakVS: Command_NewSession failed: {ex.Message}");
            }

            EmbeddedWonderLeak.Instance.NewSessionDefault();
        }
    }
}
