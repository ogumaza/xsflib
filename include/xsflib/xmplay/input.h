// SPDX-License-Identifier: MIT

// An XMPlay input plugin: a template on the traits of each format. XMPlay is a 32-bit Windows program. The plugin is
// therefore a 32-bit DLL (see xsflib_add_xmplay_plugin). XMPlay calls it through the input interface of the XMPlay
// plugin SDK (xmpin.h): to check a file, to read its length and tags, and to open, decode and seek it. Length and fade
// come from the tags, or from the defaults on the options page of the plugin. The text that the plugin shows of a file,
// its tags and its info windows, comes from xsflib/xmplay/info_text.h.
//
// The player of the format runs the emulation. By default the plugin renders ahead on a worker thread and buffers the
// audio (see xsflib/player/render_ahead.h). At the start and after a seek, playback waits until three seconds are
// buffered, or until the track ends. Seeks well within the buffer are instant. Seeks further ahead wait for rendering
// to reach the target. A player with snapshots takes them every few seconds on tracks longer than the buffer. Seeking
// back before the buffered audio then restores the latest snapshot before the target and renders from there. Without
// snapshots, such a seek renders from the start of the track. With rendering ahead turned off, Process renders each
// block itself. A player with snapshots then takes them on every track.
//
// The options page (xsflib/xmplay/options_page.h) sets the settings of xsflib/player/settings.h, the length and fade of
// files without a length tag, the fade curve, endless playback and rendering ahead.
//
// The plugin of a format defines its traits and XMPIN_GetInterface. XMPIN_GetInterface returns
// Plugin<Traits>::GetInterface, and xmpin.def of the SDK exports it by that name. The traits provide:
//
//   using Player            the player of the format (see xsflib/player/playback.h)
//   using Set               the set that the loader of the format assembles and Player::Load takes
//   static LoadSet          (path, reader, set, separators) -> std::optional<std::string>, the error of the loader
//   kName                   the name of the format ("xyz"): the name of the plugin in XMPlay, and the filetype tag
//   kExtensions             the extensions that play, without dots
//   kPlaybackTags           the tags of the format that set how a file plays, such as the variables of a sequence.
//                           They aren't metadata, and XMPlay doesn't show them
//   kPsfVersion             the PSF version byte of the format
//   kMaxFileSize            the largest file the plugin reads into memory
//   kVersion                the version of the plugin, for its About box
//   kAbout                  the text of the About box
//
// The foobar2000 template (xsflib/foobar2000/input.h) takes the same traits except kVersion and kAbout. It takes
// kDecoderName and the GUIDs besides. A format with both plugins can define the shared traits in one struct (see that
// template).

#pragma once

#include <windows.h>
#include <xmpin.h>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "xsflib/player/playback.h"
#include "xsflib/player/render_ahead.h"
#include "xsflib/player/settings.h"
#include "xsflib/psf/psf.h"
#include "xsflib/xmplay/info_text.h"
#include "xsflib/xmplay/options_page.h"

namespace xsflib::xmplay
{
namespace detail
{

constexpr std::size_t kBlockFrames = 1024; // frames that Process renders or reads at a time

// The first XMPlay with 64-bit file sizes and seeks in XMPFUNC_FILE (GetSize64 and Seek64): 3.8.2.
constexpr DWORD kMinXmplayVersion = 0x03080200;

// `text` in UTF-16, for the Windows functions.
inline std::wstring Wide(std::string_view text)
{
    if (text.empty())
    {
        return {};
    }

    const int size = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring wide(static_cast<std::size_t>(std::max(size, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), size);

    return wide;
}

} // namespace detail

// The XMPlay input plugin for the files of the format. XMPlay plays one file at a time: Open, then Process and
// SetPosition on its decoding thread, then Close. Meanwhile it may check and read other files on other threads
// (CheckFile and GetFileInfo), and show the tags and info of the open file on its main thread. No function lets an
// exception reach XMPlay.
template <typename Traits>
class Plugin
{
public:
    // XMPIN_GetInterface: the functions of the plugin, or nullptr when XMPlay asks for another version of the interface
    // (`face`) or is older than 3.8.2. `faceproc` gives the XMPlay functions.
    static XMPIN* GetInterface(DWORD face, InterfaceProc faceproc)
    {
        if (face != XMPIN_FACE || faceproc == nullptr)
        {
            return nullptr;
        }

        try
        {
            in_ = static_cast<XMPFUNC_IN*>(faceproc(XMPFUNC_IN_FACE));
            misc_ = static_cast<XMPFUNC_MISC*>(faceproc(XMPFUNC_MISC_FACE));
            file_ = static_cast<XMPFUNC_FILE*>(faceproc(XMPFUNC_FILE_FACE));
            text_ = static_cast<XMPFUNC_TEXT*>(faceproc(XMPFUNC_TEXT_FACE));
            if (in_ == nullptr || misc_ == nullptr || file_ == nullptr || text_ == nullptr ||
                misc_->GetVersion() < detail::kMinXmplayVersion)
            {
                return nullptr;
            }

            Page::Load(static_cast<XMPFUNC_REGISTRY*>(faceproc(XMPFUNC_REGISTRY_FACE)));

            static const std::string kExtensionList = Extensions();
            static XMPIN plugin = Interface(kExtensionList.c_str());
            return &plugin;
        }
        catch (...)
        {
            return nullptr;
        }
    }

private:
    using Player = typename Traits::Player;
    using Playback = player::Playback<Player>;
    using Options = player::PlaybackOptions<Player>;
    using Page = OptionsPage<Traits>;
    using Settings = typename Page::Settings;

    // Closes an XMPFILE that the plugin opened.
    struct FileCloser
    {
        void operator()(void* file) const
        {
            file_->Close(file);
        }
    };

    using OpenedFile = std::unique_ptr<void, FileCloser>;

    // Windows paths never contain '|'. With it among the separators, a set in an archive whose file paths read
    // archive|file finds its libraries in the archive.
    static constexpr std::string_view kSeparators = "/\\|";

    static constexpr float kSampleScale = 1.0f / 32768.0f; // 16-bit samples to XMPlay floats

    // The interface that GetInterface gives XMPlay.
    static XMPIN Interface(const char* extensions)
    {
        XMPIN plugin{};
        plugin.flags = XMPIN_FLAG_OPTIONS;
        plugin.name = Traits::kName;
        plugin.exts = extensions;
        plugin.About = About;
        plugin.CheckFile = CheckFile;
        plugin.GetFileInfo = FileInfo;
        plugin.Open = Open;
        plugin.Close = Close;
        plugin.SetFormat = SetFormat;
        plugin.GetTags = OpenTags;
        plugin.GetInfoText = InfoText;
        plugin.GetGeneralInfo = GeneralInfo;
        plugin.GetMessage = MessageInfo;
        plugin.SetPosition = SetPosition;
        plugin.Process = Process;
        plugin.Options = Page::Handle;

        return plugin;
    }

    // The exts of XMPIN: the name of the file type, then the extensions separated by '/'. c_str() ends the list with
    // '\0'.
    static std::string Extensions()
    {
        std::string list = Traits::kName;
        list += '\0';
        for (std::size_t i = 0; i < Traits::kExtensions.size(); i++)
        {
            if (i != 0)
            {
                list += '/';
            }

            list += Traits::kExtensions[i];
        }

        return list;
    }

    static void WINAPI About(HWND window)
    {
        try
        {
            const std::string kCaption = std::string(Traits::kName) + " plugin";
            const std::string kText = kCaption + " " + Traits::kVersion + "\n\n" + Traits::kAbout;
            MessageBoxW(window, detail::Wide(kText).c_str(), detail::Wide(kCaption).c_str(),
                        MB_OK | MB_ICONINFORMATION);
        }
        catch (...)
        {
        }
    }

    // Whether `file` starts with the PSF signature and the version of the format.
    static BOOL WINAPI CheckFile(const char* /*filename*/, XMPFILE file)
    {
        if (file == nullptr)
        {
            return FALSE;
        }

        uint8_t head[4] = {};
        file_->Seek64(file, 0);
        if (file_->Read(file, head, sizeof(head)) != sizeof(head))
        {
            return FALSE;
        }

        return head[0] == 'P' && head[1] == 'S' && head[2] == 'F' && head[3] == Traits::kPsfVersion;
    }

    // The number of tracks in `file`: 1, or 0 when it isn't a file of the format. Gives the length and the tags of the
    // track in memory from the XMPlay Alloc. XMPlay frees it.
    static DWORD WINAPI FileInfo(const char* /*filename*/, XMPFILE file, float** length, char** tags)
    {
        try
        {
            psf::PsfFile psf;
            if (file == nullptr || !ReadPsf(file, psf))
            {
                return 0;
            }

            const float seconds = Duration(psf.tags, Page::Current());
            const std::string block = TagBlock(psf.tags);
            if (length != nullptr)
            {
                auto* lengths = static_cast<float*>(misc_->Alloc(sizeof(float)));
                if (lengths != nullptr)
                {
                    lengths[0] = seconds;
                }

                *length = lengths;
            }

            if (tags != nullptr)
            {
                *tags = detail::CopyForXmplay(block, misc_);
            }

            return 1;
        }
        catch (...)
        {
            return 0;
        }
    }

    // Opens a file for playback: reads it and its libraries, and starts the player. Returns 2, or 0 when the file
    // doesn't play. 2 lets XMPlay close `file`: the plugin has read it.
    static DWORD WINAPI Open(const char* filename, XMPFILE file)
    {
        CloseTrack();
        if (filename == nullptr)
        {
            return 0;
        }

        try
        {
            const std::string path = filename;
            std::vector<uint8_t> data;
            if (file != nullptr ? !ReadWhole(file, data) : !ReadPath(path, data))
            {
                return 0;
            }

            psf::PsfFile psf;
            if (psf::ParsePsf(data, psf, false) || psf.version != Traits::kPsfVersion)
            {
                return 0;
            }

            // The file and its libraries, read through the XMPlay file functions.
            const psf::FileReader reader = [&](const std::string& library, std::vector<uint8_t>& out)
            {
                if (library == path)
                {
                    out = data;
                    return true;
                }

                return ReadPath(library, out);
            };
            typename Traits::Set set;
            if (Traits::LoadSet(path, reader, set, kSeparators))
            {
                return 0;
            }

            const Settings settings = Page::Current();
            auto playback = std::make_unique<Playback>();
            if (!playback->Open(std::move(set), OptionsFrom(settings)) || !playback->Start())
            {
                return 0;
            }

            if constexpr (Playback::kSampleRate == 0)
            {
                set_rate_ = playback->SampleRate();
            }

            // Start has found the first sound. The length of the playback is then the length of the track. Endless
            // playback shows the length from the tags.
            const player::TrackLength length = LengthOf(psf.tags, settings);
            const float seconds =
                settings.endless ? Duration(psf.tags, settings)
                                 : static_cast<float>(static_cast<double>(playback->LengthFrames()) / SampleRate());
            if (settings.render_ahead)
            {
                ahead_ = std::make_unique<player::RenderAhead>(std::move(playback));
            }
            else
            {
                playback_ = std::move(playback);
            }

            buffer_.resize(2 * detail::kBlockFrames);

            {
                std::lock_guard lock(track_mutex_);
                tags_ = std::move(psf.tags);
                length_ = length;
                open_ = true;
            }

            in_->SetLength(seconds, TRUE);

            return 2;
        }
        catch (...)
        {
            CloseTrack();
            return 0;
        }
    }

    static void WINAPI Close()
    {
        CloseTrack();
    }

    // The rate of the frames of the open track.
    static int SampleRate()
    {
        if constexpr (Playback::kSampleRate != 0)
        {
            return Playback::kSampleRate;
        }
        else
        {
            return set_rate_.load();
        }
    }

    // The format of the samples of Process: stereo at the rate of the player, from 16-bit samples.
    static void WINAPI SetFormat(XMPFORMAT* format)
    {
        if (format == nullptr)
        {
            return;
        }

        format->rate = static_cast<DWORD>(SampleRate());
        format->chan = 2;
        format->res = 2;
    }

    // The tags of the open file, in memory from the XMPlay Alloc, or nullptr when no file is open.
    static char* WINAPI OpenTags()
    {
        try
        {
            std::lock_guard lock(track_mutex_);
            return open_ ? detail::CopyForXmplay(TagBlock(tags_), misc_) : nullptr;
        }
        catch (...)
        {
            return nullptr;
        }
    }

    // The info of the main window: the format and the sample rate. XMPlay fills in the length.
    static void WINAPI InfoText(char* format, char* /*length*/)
    {
        if (format != nullptr)
        {
            detail::WriteFormatText(format, Traits::kName, SampleRate());
        }
    }

    // The text of the General info window: lines of a heading and a value, separated by a tab.
    static void WINAPI GeneralInfo(char* buffer)
    {
        if (buffer == nullptr)
        {
            return;
        }

        try
        {
            std::string text;
            {
                std::lock_guard lock(track_mutex_);
                text = detail::GeneralInfoText(Traits::kName, SampleRate(), open_ ? &tags_ : nullptr, length_);
            }

            std::memcpy(buffer, text.c_str(), text.size() + 1);
        }
        catch (...)
        {
            buffer[0] = '\0';
        }
    }

    // The text of the Message info window: the tags of the open file, by their PSF names.
    static void WINAPI MessageInfo(char* buffer)
    {
        if (buffer == nullptr)
        {
            return;
        }

        buffer[0] = '\0';
        try
        {
            std::lock_guard lock(track_mutex_);
            if (open_)
            {
                detail::WriteMessageInfo(buffer, tags_, Traits::kPlaybackTags, text_, misc_);
            }
        }
        catch (...)
        {
        }
    }

    // Seeks to `position` milliseconds. Returns the position in seconds, or -1 when the seek fails.
    static double WINAPI SetPosition(DWORD position)
    {
        // XMPlay sets the top bit of its special positions: loops, tails and subsongs. The plugin offers none of them.
        if ((position & XMPIN_POS_SUBSONG) != 0 || (!ahead_ && !playback_))
        {
            return -1;
        }

        try
        {
            const uint64_t frame = static_cast<uint64_t>(position) * static_cast<uint64_t>(SampleRate()) / 1000;
            if (ahead_)
            {
                ahead_->Seek(frame); // Process waits for the audio there
                return position / 1000.0;
            }

            if (!playback_->Seek(frame, Cancelled))
            {
                return -1;
            }

            return static_cast<double>(playback_->Position()) / SampleRate();
        }
        catch (...)
        {
            return -1;
        }
    }

    // Writes up to `count` floats: interleaved stereo samples. Fewer than `count` ends the track.
    static DWORD WINAPI Process(float* out, DWORD count)
    {
        if (out == nullptr || (!ahead_ && !playback_))
        {
            return 0;
        }

        try
        {
            const std::size_t frames = count / 2;
            std::size_t done = 0;
            while (done < frames)
            {
                const std::size_t wanted = std::min(frames - done, detail::kBlockFrames);
                const std::size_t got = ahead_ ? ahead_->Read(buffer_.data(), wanted, Cancelled)
                                               : playback_->Render(buffer_.data(), wanted);
                if (got == 0)
                {
                    break;
                }

                for (std::size_t i = 0; i < 2 * got; i++)
                {
                    out[2 * done + i] = static_cast<float>(buffer_[i]) * kSampleScale;
                }

                done += got;
            }

            return static_cast<DWORD>(2 * done);
        }
        catch (...)
        {
            return 0;
        }
    }

    static void CloseTrack()
    {
        ahead_.reset();
        playback_.reset();

        std::lock_guard lock(track_mutex_);
        open_ = false;
        tags_.clear();
        length_ = {};
    }

    // Whether XMPlay asks the plugin to stop waiting, such as when playback stops during a long seek.
    static bool Cancelled()
    {
        return misc_->CheckCancel() != FALSE;
    }

    // Reads the whole of `file` from its start. Returns false when it can't be read or is larger than kMaxFileSize.
    static bool ReadWhole(XMPFILE file, std::vector<uint8_t>& data)
    {
        const uint64_t size = file_->GetSize64(file);
        if (size > Traits::kMaxFileSize || !file_->Seek64(file, 0))
        {
            return false;
        }

        data.resize(static_cast<std::size_t>(size));
        std::size_t done = 0;
        while (done < data.size())
        {
            const auto wanted = static_cast<DWORD>(std::min<std::size_t>(data.size() - done, std::size_t{1} << 20));
            const DWORD got = file_->Read(file, data.data() + done, wanted);
            if (got == 0)
            {
                break;
            }

            done += got;
        }

        return done == data.size();
    }

    // Reads the file at `path` through the XMPlay file functions.
    static bool ReadPath(const std::string& path, std::vector<uint8_t>& data)
    {
        const OpenedFile file(file_->Open(path.c_str()));
        return file != nullptr && ReadWhole(file.get(), data);
    }

    // Reads the tags of `file`, and checks that it's a file of the format. The program isn't read.
    static bool ReadPsf(XMPFILE file, psf::PsfFile& psf)
    {
        std::vector<uint8_t> data;
        return ReadWhole(file, data) && !psf::ParsePsf(data, psf, false) && psf.version == Traits::kPsfVersion;
    }

    // The XMPlay tags for `tags` (detail::TagBlock).
    static std::string TagBlock(const psf::Tags& tags)
    {
        return detail::TagBlock(tags, Traits::kName, Traits::kPlaybackTags, text_, misc_);
    }

    // The length and fade of a file with `tags`: from its length, fade and loop tags, or the defaults.
    static player::TrackLength LengthOf(const psf::Tags& tags, const Settings& settings)
    {
        return player::TagLength(tags, OptionsFrom(settings));
    }

    // The duration of a file with `tags` in seconds, as Playback plays it. With a length that counts from the boot, the
    // silence at the start of the sound can shorten it (see player::TagDuration).
    static float Duration(const psf::Tags& tags, const Settings& settings)
    {
        return static_cast<float>(player::TagSeconds(tags, OptionsFrom(settings)));
    }

    // How a track plays with `settings`. Every track takes snapshots: XMPlay opens files only to play them.
    static Options OptionsFrom(const Settings& settings)
    {
        Options options;
        options.default_length_ms = settings.default_length_s * 1000LL;
        options.default_fade_ms = settings.default_fade_s * 1000LL;
        options.fade_exponent = settings.fade_exponent;
        options.endless = settings.endless;
        player::ApplyTrackSettings(settings.track, options);

        return options;
    }

    // The XMPlay functions, from GetInterface.
    inline static XMPFUNC_IN* in_ = nullptr;
    inline static XMPFUNC_MISC* misc_ = nullptr;
    inline static XMPFUNC_FILE* file_ = nullptr;
    inline static XMPFUNC_TEXT* text_ = nullptr;

    // The playback of the open track. The decoding thread of XMPlay uses it.
    inline static std::unique_ptr<Playback> playback_;         // when Process renders the blocks itself
    inline static std::unique_ptr<player::RenderAhead> ahead_; // owns the Playback while rendering ahead
    inline static std::vector<int16_t> buffer_;
    inline static std::atomic<int> set_rate_{0}; // for a player whose rate depends on the set, what Start settled

    // The tags and length of the open track. The info functions read them on other threads.
    inline static std::mutex track_mutex_;
    inline static bool open_ = false;          // guarded by track_mutex_
    inline static psf::Tags tags_;             // guarded by track_mutex_
    inline static player::TrackLength length_; // guarded by track_mutex_
};

} // namespace xsflib::xmplay
