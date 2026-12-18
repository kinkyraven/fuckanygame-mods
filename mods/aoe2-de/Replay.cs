using System;
using System.IO;
using System.Text.RegularExpressions;

// DE writes length-delimited commands and simulation ticks to the recording.
// Never decode chat, positions, opponent commands or opponent resource totals.
sealed class Replay
{
    public readonly int Owner;
    public long Clock { get; private set; }
    public bool Ended { get; private set; }
    long offset;
    uint? stock;

    public Replay(string path)
    {
        var match = Regex.Match(Path.GetFileName(path), @"^MP Replay .* \(([1-8])\)\.aoe2record$", RegexOptions.IgnoreCase);
        if (!match.Success) throw new InvalidDataException("Not a player recording");
        Owner = int.Parse(match.Groups[1].Value);
    }

    // A partial record remains at offset until the next write completes it.
    public void Read(Stream input, Action<string> emit)
    {
        var rd = new BinaryReader(input);
        long end = input.Length;
        if (end < offset) throw new InvalidDataException("Recording truncated");
        if (offset == 0)
        {
            if (end < 4) return;
            input.Position = 0;
            long header = rd.ReadUInt32();
            if (header < 8 || header > 128 * 1024 * 1024) throw new InvalidDataException("Invalid header");
            if (end < header + 32) return;
            input.Position = header;
            if (rd.ReadInt32() != 5 || rd.ReadInt32() != 500)
                throw new InvalidDataException("Unsupported recording");
            input.Position = header + 16;
            if (rd.ReadInt32() != Owner) throw new InvalidDataException("Player mismatch");
            offset = header + 32;
        }

        // Seek within a buffer so a mid-game attach doesn't cause a disk seek per tick.
        long start = offset;
        if (end - start > 64 * 1024 * 1024) throw new InvalidDataException("Recording too large");
        input.Position = start;
        var buffer = new MemoryStream(rd.ReadBytes((int)(end - start)));
        rd = new BinaryReader(buffer);
        end = start + buffer.Length;
        while (!Ended && end - offset >= 4)
        {
            buffer.Position = offset - start;
            long left = end - offset;
            int op = rd.ReadInt32();
            switch (op)
            {
                case 1:
                    if (left < 8) return;
                    int size = rd.ReadInt32();
                    if (size < 1 || size > 1048576) throw new InvalidDataException("Invalid action");
                    if (left < size + 12) return;
                    int action = rd.ReadByte();
                    if (action == 255) Ended = true;
                    else if (size >= 4 && rd.ReadByte() == Owner && rd.ReadUInt16() == size - 4)
                        Command(action, size - 4, rd, emit);
                    offset += size + 12;
                    break;
                case 2:
                    if (left < 12) return;
                    uint dt = rd.ReadUInt32();
                    // An extended tick has a zero marker, eight 44-byte slots and a time.
                    int bytes = rd.ReadInt32() == 0 ? 368 : 8;
                    if (left < bytes) return;
                    Clock += dt;
                    if (bytes == 368)
                    {
                        long slot = buffer.Position + (Owner - 1) * 44;
                        buffer.Position = slot + 32;
                        if (rd.ReadInt32() == Owner)
                        {
                            buffer.Position = slot + 4;
                            uint total = rd.ReadUInt32();
                            if (total > stock) emit("gather");
                            stock = total;
                        }
                    }
                    offset += bytes;
                    break;
                case 3:
                    if (left < 16) return;
                    offset += 16;
                    break;
                case 4:
                    if (left < 12) return;
                    buffer.Position += 4;
                    uint length = rd.ReadUInt32();
                    if (length > 1048576) throw new InvalidDataException("Invalid chat");
                    if (left < length + 12) return;
                    offset += length + 12;
                    break;
                case 6:
                    Ended = true;
                    break;
                default:
                    // A saved chapter starts with the absolute offset of the next operation.
                    if (op > offset + 8 && op <= 128 * 1024 * 1024)
                    {
                        if (left < 8 || op > end) return;
                        if (rd.ReadInt32() == 0) { offset = op; break; }
                    }
                    throw new InvalidDataException("Unsupported record " + op);
            }
        }
    }

    void Command(int action, int length, BinaryReader rd, Action<string> emit)
    {
        switch (action)
        {
            case 11: Ended = true; break;
            case 0: case 3: case 38: case 120: emit("order"); break;
            case 21: case 33: case 107: emit("attack"); break;
            case 102: case 105: case 110: emit("build"); break;
            case 122: case 123: emit("market"); break;
            case 101:
                if (length < 8) break;
                rd.BaseStream.Position += 6;
                int tech = rd.ReadUInt16();
                emit(tech >= 101 && tech <= 103 ? "advance" : "research");
                break;
            case 129:
                if (length < 12) break;
                rd.BaseStream.Position += 8;
                int unit = rd.ReadUInt16();
                if (rd.ReadInt16() > 0) emit(unit == 83 || unit == 293 ? "villager" : "train");
                break;
        }
    }
}
