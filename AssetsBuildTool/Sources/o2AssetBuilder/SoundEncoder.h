#pragma once

#include "o2/Assets/Types/SoundAsset.h"
#include "o2/Utils/Types/String.h"

namespace o2
{
    // Encodes interleaved 16-bit samples into an IMA ADPCM WAV file (4 bits a sample), mono or stereo
    bool SaveAdpcmWav(const Vector<Int16>& samples, int channels, int sampleRate, const String& fileName);

    // Decodes the sound file into interleaved 16-bit samples
    bool DecodeSound(const String& fileName, Vector<Int16>& samples, int& channels, int& sampleRate);

    // Writes the sound in the encoding: ADPCM by the built-in encoder, MP3 by the command of the compression tools
    // config. False when it can't, the caller copies the source then
    bool EncodeSound(const String& source, const String& target, const SoundAsset::PlatformMeta& meta, String& error);
}
