#pragma once

#include "o2/Assets/Types/SoundAsset.h"
#include "o2/Utils/Types/String.h"

namespace o2
{
    // Encodes interleaved 16-bit samples into an IMA ADPCM WAV file (4 bits a sample), mono or stereo
    bool SaveAdpcmWav(const Vector<Int16>& samples, int channels, int sampleRate, const String& fileName);

    // Decodes the sound file into interleaved 16-bit samples
    bool DecodeSound(const String& fileName, Vector<Int16>& samples, int& channels, int& sampleRate);

    // Encodes interleaved 16-bit samples into an Ogg Vorbis file of the quality (-1..10, as oggenc's -q); the same
    // samples make the same bytes
    bool SaveOggVorbis(const Vector<Int16>& samples, int channels, int sampleRate, float quality, const String& fileName);

    // Mixes interleaved samples of the channels down to one
    Vector<Int16> MixToMono(const Vector<Int16>& samples, int channels);

    // Writes the sound in the encoding: ADPCM and Vorbis by the built-in encoders, MP3 by the command of the compression
    // tools config ({input}, {output}, {bitrate}, {channels}). False when it can't, the caller copies the source then
    bool EncodeSound(const String& source, const String& target, const SoundAsset::PlatformMeta& meta, String& error);
}
