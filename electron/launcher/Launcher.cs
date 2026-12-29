using System;
using System.Diagnostics;
using System.IO;
using System.Text;
using System.Windows.Forms;

namespace TgBotClientLauncher
{
    internal static class Program
    {
        [STAThread]
        private static int Main(string[] args)
        {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);

            string root = Path.GetDirectoryName(Application.ExecutablePath);
            if (string.IsNullOrEmpty(root))
            {
                root = AppDomain.CurrentDomain.BaseDirectory.TrimEnd(Path.DirectorySeparatorChar);
            }

            string modulesDir = Path.Combine(root, "modules");
            string corePath = Path.Combine(modulesDir, "TG-Bot-Client-Core.exe");
            string tdataDir = Path.Combine(root, "tdata");
            string logFile = Path.Combine(root, "log.txt");

            if (!File.Exists(corePath))
            {
                MessageBox.Show(
                    "TG-Bot-Client-Core.exe was not found in:\n" + modulesDir +
                    "\n\nExtract the whole TG-Bot-Client-Portable.zip folder before starting the app.",
                    "TG Bot Client", MessageBoxButtons.OK, MessageBoxIcon.Error);
                return 1;
            }

            try
            {
                Directory.CreateDirectory(tdataDir);
                if (!File.Exists(logFile))
                {
                    File.WriteAllText(logFile, "", new UTF8Encoding(false));
                }
            }
            catch (Exception ex)
            {
                MessageBox.Show(
                    "Could not prepare the app folders next to the launcher:\n" + ex.Message,
                    "TG Bot Client", MessageBoxButtons.OK, MessageBoxIcon.Error);
                return 1;
            }

            ProcessStartInfo startInfo = new ProcessStartInfo();
            startInfo.FileName = corePath;
            startInfo.WorkingDirectory = root;
            startInfo.UseShellExecute = false;
            startInfo.EnvironmentVariables["TG_BOT_DATA_DIR"] = tdataDir;
            startInfo.EnvironmentVariables["TG_BOT_LOG_FILE"] = logFile;
            startInfo.EnvironmentVariables["TG_BOT_PORTABLE"] = "1";

            if (args != null && args.Length > 0)
            {
                StringBuilder arguments = new StringBuilder();
                for (int i = 0; i < args.Length; i++)
                {
                    if (i > 0) arguments.Append(' ');
                    arguments.Append('"').Append(args[i].Replace("\"", "\\\"")).Append('"');
                }
                startInfo.Arguments = arguments.ToString();
            }

            try
            {
                Process.Start(startInfo);
                return 0;
            }
            catch (Exception ex)
            {
                MessageBox.Show(
                    "Could not start TG Bot Client:\n" + ex.Message,
                    "TG Bot Client", MessageBoxButtons.OK, MessageBoxIcon.Error);
                return 1;
            }
        }
    }
}
