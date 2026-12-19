// Windows .NET Framework 4.x console app. ReleaseInfo.cs is generated from
// a verified EU build and pins this release's patch hash.
using System;
using System.Diagnostics;
using System.IO;
using System.Security.Cryptography;
using System.Text;
using System.Windows.Forms;

internal static class ApplyPatch
{
    const string ExistingVideoMod = "9951a5f06097e52d61d0d8c89f0fae1606a812260e1d9c2b4bbf14f29ea29571";
    const int VideoSector = 178 * 2352;
    const string RepairedVideo = "981f6c34e0312504843524f3cc9a01b65f89563a955945efe7c0e31a03f05a38";
    const string OutputFolder = "patched";
    static readonly string Home = AppDomain.CurrentDomain.BaseDirectory;
    static readonly byte[] Buffer = new byte[1024 * 1024];

    static string Hash(string path)
    {
        using (var sha = SHA256.Create())
        using (var file = File.OpenRead(path))
            return BitConverter.ToString(sha.ComputeHash(file)).Replace("-", "").ToLowerInvariant();
    }

    static void Require(bool valid, string message)
    {
        if (!valid) throw new InvalidDataException(message);
    }

    // BPS integers store least significant groups first. A set high bit ends the value.
    static long Number(BinaryReader reader)
    {
        long value = 0;
        for (int shift = 0; shift <= 35; shift += 7)
        {
            byte b = reader.ReadByte();
            value += (long)(b & 127) << shift;
            if ((b & 128) != 0) return value;
            value += 128L << shift;
        }
        throw new InvalidDataException("Invalid BPS integer.");
    }

    static void Transfer(Stream from, Stream to, long remaining)
    {
        while (remaining > 0)
        {
            int count = from.Read(Buffer, 0, (int)Math.Min(remaining, Buffer.Length));
            if (count == 0) throw new EndOfStreamException("Short read in source or patch.");
            to.Write(Buffer, 0, count);
            remaining -= count;
        }
    }

    // The bundled delta uses only SourceRead, TargetRead and SourceCopy.
    // Verify SHA-256 for the entire patch and both tracks, including sector data.
    static void ApplyBps(string source, string target, string patch)
    {
        using (var bps = new BinaryReader(File.OpenRead(patch)))
        using (var input = File.OpenRead(source))
        using (var output = new FileStream(target, FileMode.CreateNew, FileAccess.Write))
        {
            Require(Encoding.ASCII.GetString(bps.ReadBytes(4)) == "BPS1" &&
                    Number(bps) == input.Length && Number(bps) == ReleaseInfo.TargetBytes &&
                    Number(bps) == 0, "Unexpected patch header.");
            long relative = 0;
            while (output.Position < ReleaseInfo.TargetBytes)
            {
                long op = Number(bps);
                long count = (op >> 2) + 1;
                Require(count <= ReleaseInfo.TargetBytes - output.Position, "Invalid patch length.");
                switch (op & 3)
                {
                    case 0:
                        input.Position = output.Position;
                        Transfer(input, output, count);
                        break;
                    case 1:
                        Transfer(bps.BaseStream, output, count);
                        break;
                    case 2:
                        long move = Number(bps);
                        relative += (move & 1) == 0 ? move >> 1 : -(move >> 1);
                        input.Position = relative;
                        Transfer(input, output, count);
                        relative += count;
                        break;
                    default:
                        throw new InvalidDataException("Unsupported command in bundled patch.");
                }
            }
            Require(bps.BaseStream.Position == bps.BaseStream.Length - 12, "Unexpected patch trailer.");
        }
    }

    static void ExtractChd(string tool, string input, string directory)
    {
        // File names are passed directly to chdman, never through a command shell.
        var start = new ProcessStartInfo(tool, "extractcd -i \"" + input + "\" -o original.cue -ob original.bin") {
            WorkingDirectory = directory, UseShellExecute = false
        };
        using (var job = Process.Start(start))
        {
            job.WaitForExit();
            if (job.ExitCode != 0)
                throw new IOException("CHD extraction failed. Check the disc and free space.");
        }
    }

    // An existing video-only mod leaves sector 178's original parity in place.
    // Retain all user data. Rebuild only the Mode 2 Form 1 EDC and P/Q parity.
    // Based on ReGame Labs' tools/patch_disc.py (MIT, see included notice).
    static void RepairSector(byte[] raw)
    {
        uint crc = 0;
        for (int i = 16; i < 2072; i++)
        {
            crc ^= raw[i];
            for (int bit = 0; bit < 8; bit++)
                crc = (crc >> 1) ^ ((crc & 1) == 1 ? 0xd8018001U : 0U);
        }
        Array.Copy(BitConverter.GetBytes(crc), 0, raw, 2072, 4);
        byte[] forward = new byte[256], backward = new byte[256];
        for (int i = 0; i < 256; i++)
        {
            int j = (i << 1) ^ (i >= 128 ? 0x11d : 0);
            forward[i] = (byte)j;
            backward[i ^ j] = (byte)i;
        }
        Parity(raw, forward, backward, 2076, 86, 24, 2, 86);
        Parity(raw, forward, backward, 2248, 52, 43, 86, 88);
    }

    static void Parity(byte[] raw, byte[] forward, byte[] backward, int dest,
                       int majors, int minors, int stride, int step)
    {
        for (int major = 0; major < majors; major++)
        {
            int pos = (major >> 1) * stride + (major & 1);
            int a = 0, b = 0;
            for (int k = 0; k < minors; k++)
            {
                int value = pos < 4 ? 0 : raw[12 + pos];
                a = forward[a ^ value];
                b ^= value;
                pos = (pos + step) % (majors * minors);
            }
            a = backward[forward[a] ^ b];
            raw[dest + major] = (byte)a;
            raw[dest + majors + major] = (byte)(a ^ b);
        }
    }

    static void VerifyPreservedVideo(string target)
    {
        using (var file = File.Open(target, FileMode.Open, FileAccess.ReadWrite, FileShare.None))
        using (var sha = SHA256.Create())
        using (var reader = new BinaryReader(file, Encoding.ASCII, true))
        {
            var first = reader.ReadBytes(VideoSector);
            sha.TransformBlock(first, 0, first.Length, first, 0);
            var sector = reader.ReadBytes(2352);
            RepairSector(sector);
            using (var one = SHA256.Create())
                Require(BitConverter.ToString(one.ComputeHash(sector)).Replace("-", "").ToLowerInvariant()
                        == RepairedVideo, "Unexpected video sector.");
            file.Position = VideoSector;
            file.Write(sector, 0, sector.Length);
            int count;
            while ((count = file.Read(Buffer, 0, Buffer.Length)) > 0)
                sha.TransformBlock(Buffer, 0, count, Buffer, 0);
            sha.TransformFinalBlock(new byte[0], 0, 0);
            Require(BitConverter.ToString(sha.Hash).Replace("-", "").ToLowerInvariant()
                    == ReleaseInfo.OtherSectors, "Output track verification failed.");
        }
    }

    static bool OutputExists(string bin)
    {
        string cue = Path.ChangeExtension(bin, ".cue");
        return File.Exists(bin) || Directory.Exists(bin) || File.Exists(cue) || Directory.Exists(cue);
    }

    static void Build(string input, string output, string chdman)
    {
        string ext = Path.GetExtension(input).ToLowerInvariant();
        bool chd = ext == ".chd";
        Require(File.Exists(input) && (chd || ext == ".bin"),
                "Select a European Digimon World 2003 CHD or single-track BIN (SLES-03936).");
        Require(Path.GetExtension(output).Equals(".bin", StringComparison.OrdinalIgnoreCase),
                "Choose a .bin output path. The matching .cue will be created automatically.");
        Require(!OutputExists(output), "A BIN or CUE already exists. Choose another name or folder.\n" + output);
        string cue = Path.ChangeExtension(output, ".cue");
        string folder = Path.GetDirectoryName(output);
        string patch = Path.Combine(Home, ReleaseInfo.PatchFile);
        Require(File.Exists(patch) && Hash(patch) == ReleaseInfo.Patch,
                "The BPS file is missing or changed. Extract the entire patch ZIP and try again.");
        if (chd)
        {
            Require(chdman != null, "CHD input needs a separate copy of chdman.exe from MAME.\n" +
                    "Add --chdman <path to chdman.exe> or choose a single-track BIN.");
            Require(File.Exists(chdman) && Path.GetFileName(chdman).Equals("chdman.exe", StringComparison.OrdinalIgnoreCase),
                    "Select chdman.exe from your MAME installation.");
        }

        string work = Path.Combine(folder, ".dw2003-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(work);
        string raw = chd ? Path.Combine(work, "original.bin") : input;
        string target = Path.Combine(work, "tracker.bin");
        string tempCue = Path.Combine(work, "tracker.cue");
        try
        {
            if (chd)
            {
                Console.WriteLine("Extracting your CHD to a temporary folder...");
                ExtractChd(chdman, input, work);
            }
            Console.WriteLine("Checking the European game track...");
            string found = Hash(raw);
            Require(found != ReleaseInfo.Target, "This disc already includes DigiTracker.");
            bool preserve = found == ExistingVideoMod;
            Require(found == ReleaseInfo.Source || preserve,
                    "Use a clean European SLES-03936 disc or the supported video-only variant.\nTrack SHA-256: " + found);
            Console.WriteLine(preserve ? "Preserving the existing video mod." : "Keeping original PAL timing.");
            Console.WriteLine("Applying DigiTracker and verifying the result...");
            ApplyBps(raw, target, patch);
            if (preserve) VerifyPreservedVideo(target);
            else Require(Hash(target) == ReleaseInfo.Target, "Output track verification failed.");
            string trackName = Path.GetFileName(output);
            File.WriteAllText(tempCue, "FILE \"" + trackName + "\" BINARY\r\n  TRACK 01 MODE2/2352\r\n    INDEX 01 00:00:00\r\n",
                              new UTF8Encoding(false));
            File.Move(tempCue, cue);
            try { File.Move(target, output); }
            catch { File.Move(cue, tempCue); throw; }
            Console.WriteLine("\nVerified. Keep the BIN and CUE together. Open this file in your emulator\n" + cue);
        }
        finally
        {
            try
            {
                // Only remove named files in the private scratch folder for this run.
                foreach (string name in new[] { "original.cue", "original.bin", "tracker.cue", "tracker.bin" })
                    File.Delete(Path.Combine(work, name));
                Directory.Delete(work, false);
            }
            catch (Exception e) { Console.Error.WriteLine("Temporary folder retained at " + work + "\n" + e.Message); }
        }
    }

    [STAThread]
    static int Main(string[] args)
    {
        // Only run an explicitly selected extractor. Never search the disc folder or PATH.
        string chdman = null;
        int count = args.Length;
        if (count >= 2 && args[count - 2] == "--chdman")
        {
            chdman = args[count - 1];
            count -= 2;
        }
        bool interactive = count < 2 && chdman == null && !Console.IsInputRedirected;
        try
        {
            Console.WriteLine("DIGIMON WORLD 2003  |  DIGITRACKER\n");
            bool help = count == 1 && args[0] == "--help";
            if (help || count > 2 || (count == 0 && chdman != null) ||
                (count > 0 && args[count - 1] == "--chdman"))
            {
                interactive = false;
                Console.WriteLine("ApplyPatch.exe [input.bin|input.chd [output.bin] [--chdman path-to-chdman.exe]]");
                Console.WriteLine("BIN works directly. CHD requires your own copy of chdman.exe from MAME.");
                Console.WriteLine("Creates patched\\<original name>.bin and a matching .cue beside the input by default.");
                return help ? 0 : 1;
            }
            string input;
            if (count == 0)
            {
                using (var pick = new OpenFileDialog { Title = "Choose Digimon World 2003 (Europe)", Filter = "Game discs (*.chd, *.bin)|*.chd;*.bin" })
                {
                    if (pick.ShowDialog() != DialogResult.OK) { interactive = false; return 0; }
                    input = pick.FileName;
                }
            }
            else input = Path.GetFullPath(args[0]);
            string outputName = Path.ChangeExtension(Path.GetFileName(input), ".bin");
            string output = count == 2 ? Path.GetFullPath(args[1]) :
                Path.Combine(Path.GetDirectoryName(input), OutputFolder, outputName);
            while (interactive && OutputExists(output))
            {
                using (var save = new SaveFileDialog { Title = "BIN or CUE already exists. Choose another folder or name.",
                    InitialDirectory = Path.GetDirectoryName(output),
                    FileName = Path.GetFileName(output), Filter = "BIN track|*.bin", DefaultExt = "bin", OverwritePrompt = false })
                {
                    if (save.ShowDialog() != DialogResult.OK) { interactive = false; return 0; }
                    output = save.FileName;
                }
            }
            bool chd = Path.GetExtension(input).Equals(".chd", StringComparison.OrdinalIgnoreCase);
            if (chd && chdman == null && (interactive || count == 0))
            {
                Console.WriteLine("For CHD input, select your own chdman.exe from MAME. BIN input needs no extra tool.");
                using (var pick = new OpenFileDialog {
                    Title = "CHD extraction requires chdman.exe. Select it from your MAME installation.",
                    Filter = "MAME CHD tool (chdman.exe)|chdman.exe", RestoreDirectory = true })
                {
                    if (pick.ShowDialog() != DialogResult.OK) { interactive = false; return 0; }
                    chdman = pick.FileName;
                }
            }
            Build(input, output, chd && chdman != null ? Path.GetFullPath(chdman) : null);
            return 0;
        }
        catch (Exception e)
        {
            Console.Error.WriteLine("\nPatch stopped. Your original disc was left unchanged.\n" + e.Message);
            return 1;
        }
        finally
        {
            if (interactive) { Console.WriteLine("\nPress Enter to close."); Console.ReadLine(); }
        }
    }
}
