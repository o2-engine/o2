#include "o2/stdafx.h"
#include "SoundEncoder.h"

#include "miniaudio.h"

#include "o2/Utils/FileSystem/File.h"
#include "o2/Utils/FileSystem/FileSystem.h"
#include "o2AssetBuilder/ImageCompressor.h"

#include <cstdlib>

namespace o2
{
    namespace
    {
        const int kIndexTable[16] = { -1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8 };
        const int kStepTable[89] = {
            7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
            107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
            876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428,
            4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350,
            22385, 24623, 27086, 29794, 32767 };

        constexpr int kBlockBytesPerChannel = 512;
        constexpr int kSamplesPerBlock = (kBlockBytesPerChannel - 4)*2 + 1;

        struct AdpcmChannel
        {
            int predictor = 0;
            int index = 0;

            // The nibble whose decoded value is the nearest to the sample, the state moves as the decoder's does
            UInt8 Encode(int sample)
            {
                int step = kStepTable[index];
                int best = 0, bestError = INT_MAX, bestPredictor = predictor;
                for (int nibble = 0; nibble < 16; nibble++)
                {
                    int diff = step >> 3;
                    if (nibble & 1) diff += step >> 2;
                    if (nibble & 2) diff += step >> 1;
                    if (nibble & 4) diff += step;
                    if (nibble & 8) diff = -diff;

                    int decoded = Math::Clamp(predictor + diff, -32768, 32767);
                    int error = std::abs(sample - decoded);
                    if (error < bestError)
                    {
                        best = nibble;
                        bestError = error;
                        bestPredictor = decoded;
                    }
                }

                predictor = bestPredictor;
                index = Math::Clamp(index + kIndexTable[best], 0, 88);
                return (UInt8)best;
            }
        };

        void PutU16(Vector<UInt8>& out, int value)
        {
            out.Add((UInt8)(value & 0xFF));
            out.Add((UInt8)((value >> 8) & 0xFF));
        }

        void PutU32(Vector<UInt8>& out, UInt value)
        {
            for (int i = 0; i < 4; i++)
                out.Add((UInt8)((value >> (i*8)) & 0xFF));
        }

        void PutTag(Vector<UInt8>& out, const char* tag)
        {
            for (int i = 0; i < 4; i++)
                out.Add((UInt8)tag[i]);
        }
    }

    bool SaveAdpcmWav(const Vector<Int16>& samples, int channels, int sampleRate, const String& fileName)
    {
        if (channels < 1 || channels > 2 || sampleRate <= 0)
            return false;

        int frames = samples.Count()/channels;
        int blocks = Math::Max(1, (frames + kSamplesPerBlock - 1)/kSamplesPerBlock);
        int blockAlign = kBlockBytesPerChannel*channels;

        auto sampleAt = [&](int frame, int channel) {
            frame = Math::Min(frame, frames - 1);
            return frame < 0 ? 0 : (int)samples[frame*channels + channel];
        };

        Vector<UInt8> data;
        data.Reserve(blocks*blockAlign);
        AdpcmChannel state[2];
        for (int block = 0; block < blocks; block++)
        {
            int first = block*kSamplesPerBlock;
            for (int channel = 0; channel < channels; channel++)
            {
                state[channel].predictor = sampleAt(first, channel);
                PutU16(data, state[channel].predictor);
                data.Add((UInt8)state[channel].index);
                data.Add(0);
            }

            // Decoders take the length from the data size, so the last block stops at the last sample's group
            int groups = (kSamplesPerBlock - 1)/8;
            if (block == blocks - 1)
                groups = Math::Max(0, (frames - first - 1 + 7)/8);

            for (int group = 0; group < groups; group++)
            {
                for (int channel = 0; channel < channels; channel++)
                {
                    for (int i = 0; i < 4; i++)
                    {
                        int frame = first + 1 + group*8 + i*2;
                        UInt8 low = state[channel].Encode(sampleAt(frame, channel));
                        UInt8 high = state[channel].Encode(sampleAt(frame + 1, channel));
                        data.Add((UInt8)(low | (high << 4)));
                    }
                }
            }
        }

        Vector<UInt8> file;
        PutTag(file, "RIFF");
        PutU32(file, (UInt)(4 + 8 + 20 + 8 + 4 + 8 + data.Count()));
        PutTag(file, "WAVE");

        PutTag(file, "fmt ");
        PutU32(file, 20);
        PutU16(file, 0x11);
        PutU16(file, channels);
        PutU32(file, (UInt)sampleRate);
        PutU32(file, (UInt)((Int64)sampleRate*blockAlign/kSamplesPerBlock));
        PutU16(file, blockAlign);
        PutU16(file, 4);
        PutU16(file, 2);
        PutU16(file, kSamplesPerBlock);

        PutTag(file, "fact");
        PutU32(file, 4);
        PutU32(file, (UInt)frames);

        PutTag(file, "data");
        PutU32(file, (UInt)data.Count());
        file.Add(data);

        o2FileSystem.FolderCreate(o2FileSystem.ExtractPathStr(fileName));
        OutFile out(fileName);
        if (!out.IsOpened())
            return false;

        out.WriteData(file.Data(), (UInt)file.Count());
        return true;
    }

    bool DecodeSound(const String& fileName, Vector<Int16>& samples, int& channels, int& sampleRate)
    {
        InFile file(fileName);
        if (!file.IsOpened())
            return false;

        Vector<UInt8> bytes;
        bytes.Resize((int)file.GetDataSize());
        file.ReadData(bytes.Data(), (UInt)bytes.Count());

        ma_decoder decoder;
        ma_decoder_config config = ma_decoder_config_init(ma_format_s16, 0, 0);
        if (ma_decoder_init_memory(bytes.Data(), bytes.Count(), &config, &decoder) != MA_SUCCESS)
            return false;

        channels = (int)decoder.outputChannels;
        sampleRate = (int)decoder.outputSampleRate;

        samples.Clear();
        Int16 buffer[4096];
        ma_uint64 framesPerRead = 4096/Math::Max(channels, 1);
        while (true)
        {
            ma_uint64 read = 0;
            ma_result result = ma_decoder_read_pcm_frames(&decoder, buffer, framesPerRead, &read);
            for (ma_uint64 i = 0; i < read*(ma_uint64)channels; i++)
                samples.Add(buffer[i]);

            if (result != MA_SUCCESS || read < framesPerRead)
                break;
        }

        ma_decoder_uninit(&decoder);
        return channels > 0 && !samples.IsEmpty();
    }

    bool EncodeSound(const String& source, const String& target, const SoundAsset::PlatformMeta& meta, String& error)
    {
        if (meta.encoding == SoundAsset::Encoding::Adpcm)
        {
            Vector<Int16> samples;
            int channels = 0, sampleRate = 0;
            if (!DecodeSound(source, samples, channels, sampleRate))
            {
                error = "can't decode the source";
                return false;
            }

            if (channels > 2)
            {
                error = "ADPCM keeps at most 2 channels, the source has " + (String)channels;
                return false;
            }

            if (!SaveAdpcmWav(samples, channels, sampleRate, target))
            {
                error = "can't write " + target;
                return false;
            }

            return true;
        }

        if (meta.encoding == SoundAsset::Encoding::Mp3)
        {
            auto& commands = ImageCompressor::mConfig.soundCommands;
            String command;
            if (commands.ContainsKey(::GetEnginePlatform()))
                commands[::GetEnginePlatform()].TryGetValue(SoundAsset::Encoding::Mp3, command);

            if (command.IsEmpty())
            {
                error = "no MP3 encoder command for this host in the compression tools config";
                return false;
            }

            o2FileSystem.FileDelete(target);
            o2FileSystem.FolderCreate(o2FileSystem.ExtractPathStr(target));
            command.ReplaceAll("{input}", source);
            command.ReplaceAll("{output}", target);
            command.ReplaceAll("{bitrate}", (String)Math::Clamp(meta.bitrate, 32, 320));
            if (::GetEnginePlatform() == Platform::Windows)
                command = "\"" + command + "\"";

            int result = system(command.Data());
            if (result != 0 || !o2FileSystem.IsFileExist(target) || o2FileSystem.GetFileInfo(target).size == 0)
            {
                error = "the MP3 encoder command failed (" + (String)result + "): " + command;
                o2FileSystem.FileDelete(target);
                return false;
            }

            return true;
        }

        error = "nothing to encode";
        return false;
    }
}
