#include "o2/stdafx.h"
#include "SoundEncoder.h"

#include "miniaudio.h"
#include "vorbis/vorbisenc.h"

#include "o2/Utils/FileSystem/File.h"
#include "o2/Utils/FileSystem/FileSystem.h"
#include "o2AssetBuilder/ImageCompressor.h"

#include <cstdlib>
#include <vector>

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

    bool SaveOggVorbis(const Vector<Int16>& samples, int channels, int sampleRate, float quality, const String& fileName)
    {
        if (channels < 1 || channels > 8 || sampleRate <= 0)
            return false;

        vorbis_info info;
        vorbis_info_init(&info);
        if (vorbis_encode_init_vbr(&info, channels, sampleRate, Math::Clamp(quality, -1.0f, 10.0f)/10.0f) != 0)
        {
            vorbis_info_clear(&info);
            return false;
        }

        vorbis_comment comment;
        vorbis_comment_init(&comment);
        vorbis_dsp_state dsp;
        vorbis_analysis_init(&dsp, &info);
        vorbis_block block;
        vorbis_block_init(&dsp, &block);
        ogg_stream_state stream;
        ogg_stream_init(&stream, 1);

        std::vector<UInt8> file;
        ogg_page page;
        auto putPage = [&]() {
            file.insert(file.end(), page.header, page.header + page.header_len);
            file.insert(file.end(), page.body, page.body + page.body_len);
        };

        ogg_packet header, headerComment, headerCode;
        vorbis_analysis_headerout(&dsp, &comment, &header, &headerComment, &headerCode);
        ogg_stream_packetin(&stream, &header);
        ogg_stream_packetin(&stream, &headerComment);
        ogg_stream_packetin(&stream, &headerCode);
        while (ogg_stream_flush(&stream, &page) != 0)
            putPage();

        auto drain = [&]() {
            ogg_packet packet;
            while (vorbis_analysis_blockout(&dsp, &block) == 1)
            {
                vorbis_analysis(&block, nullptr);
                vorbis_bitrate_addblock(&block);
                while (vorbis_bitrate_flushpacket(&dsp, &packet))
                {
                    ogg_stream_packetin(&stream, &packet);
                    while (ogg_stream_pageout(&stream, &page) != 0)
                        putPage();
                }
            }
        };

        const int framesPerWrite = 4096;
        int frames = samples.Count()/channels;
        for (int first = 0; first < frames; first += framesPerWrite)
        {
            int count = Math::Min(framesPerWrite, frames - first);
            float** buffer = vorbis_analysis_buffer(&dsp, count);
            for (int i = 0; i < count; i++)
                for (int c = 0; c < channels; c++)
                    buffer[c][i] = samples[(first + i)*channels + c]/32768.0f;

            vorbis_analysis_wrote(&dsp, count);
            drain();
        }

        vorbis_analysis_wrote(&dsp, 0);
        drain();
        while (ogg_stream_flush(&stream, &page) != 0)
            putPage();

        ogg_stream_clear(&stream);
        vorbis_block_clear(&block);
        vorbis_dsp_clear(&dsp);
        vorbis_comment_clear(&comment);
        vorbis_info_clear(&info);

        o2FileSystem.FolderCreate(o2FileSystem.ExtractPathStr(fileName));
        OutFile out(fileName);
        if (!out.IsOpened())
            return false;

        out.WriteData(file.data(), (UInt)file.size());
        return true;
    }

    Vector<Int16> MixToMono(const Vector<Int16>& samples, int channels)
    {
        if (channels <= 1)
            return samples;

        Vector<Int16> mono;
        int frames = samples.Count()/channels;
        mono.Reserve(frames);
        for (int i = 0; i < frames; i++)
        {
            int sum = 0;
            for (int c = 0; c < channels; c++)
                sum += samples[i*channels + c];

            mono.Add((Int16)(sum/channels));
        }

        return mono;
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

    namespace
    {
        bool ChannelsOf(const String& fileName, int& channels)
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
            ma_decoder_uninit(&decoder);
            return channels > 0;
        }

        bool EncodeBuiltIn(const String& source, const String& target, const SoundAsset::PlatformMeta& meta, String& error)
        {
            Vector<Int16> samples;
            int channels = 0, sampleRate = 0;
            if (!DecodeSound(source, samples, channels, sampleRate))
            {
                error = "can't decode the source";
                return false;
            }

            if (meta.mono && channels > 1)
            {
                samples = MixToMono(samples, channels);
                channels = 1;
            }

            if (meta.encoding == SoundAsset::Encoding::Vorbis)
            {
                if (!SaveOggVorbis(samples, channels, sampleRate, meta.quality, target))
                {
                    error = "can't encode Vorbis into " + target;
                    return false;
                }

                return true;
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
    }

    bool EncodeSound(const String& source, const String& target, const SoundAsset::PlatformMeta& meta, String& error)
    {
        if (meta.encoding == SoundAsset::Encoding::Adpcm || meta.encoding == SoundAsset::Encoding::Vorbis)
            return EncodeBuiltIn(source, target, meta, error);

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

            int channels = 0;
            if (command.Contains("{channels}") && !ChannelsOf(source, channels))
            {
                error = "can't decode the source";
                return false;
            }

            o2FileSystem.FileDelete(target);
            o2FileSystem.FolderCreate(o2FileSystem.ExtractPathStr(target));
            command.ReplaceAll("{input}", source);
            command.ReplaceAll("{output}", target);
            command.ReplaceAll("{bitrate}", (String)Math::Clamp(meta.bitrate, 32, 320));
            command.ReplaceAll("{channels}", (String)(meta.mono ? 1 : channels));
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
