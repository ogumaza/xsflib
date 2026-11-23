// SPDX-License-Identifier: MIT

// A foobar2000 input component: a template on the traits of each format. PSF tags are shown as metadata (game as album,
// year as date). Length and fade come from the tags, or from the defaults in Advanced preferences > Decoding > the
// decoder of the format. The curve of the fade and the settings of xsflib/player/settings.h come from there too: the
// silence at the start, the silences before and after a track, the passes and the fade of a loop, and whether the tags
// count. The tags can be edited.
//
// The player of the format runs the emulation. While playing, the component renders ahead on a worker thread and
// buffers the audio (see xsflib/player/render_ahead.h). At the start and after a seek, playback waits until three
// seconds are buffered, or until the track ends. Seeks well within the buffer are instant. Seeks further ahead wait for
// rendering to reach the target. A player with snapshots takes them every few seconds on tracks longer than the buffer.
// Seeking back before the buffered audio then restores the latest snapshot before the target and renders from there.
// Without snapshots, such a seek renders from the start of the track. With rendering ahead turned off, decode_run
// renders each block itself. A player with snapshots then takes them on every track.
//
// The component of a format defines its traits, then a Settings<Traits> and an input factory for Input<Traits>, in that
// order. The component declares its file type and version with the macros of the SDK. The traits provide:
//
//   using Player            the player of the format (see xsflib/player/playback.h)
//   using Set               the set that the loader of the format assembles and Player::Load takes
//   static LoadSet          (path, reader, set, separators) -> std::optional<std::string>, the error of the loader
//   kName                   the name of the format ("xyz"), in messages and the codec field
//   kDecoderName            the name of the input and of the branch of its settings ("xyz decoder")
//   kExtensions             the extensions that play, without dots
//   kPsfVersion             the PSF version byte of the format
//   kMaxFileSize            the largest file the component reads into memory
//   kPlaybackTags           the tags of the format that set how a file plays, such as the variables of a sequence: a
//                           std::array of names, or an empty one. They aren't metadata. foobar2000 doesn't show them,
//                           and editing the tags keeps them as they are
//   kInputGuid, kBranchGuid, kLengthGuid, kFadeGuid, kFadeExponentGuid, kEndlessGuid, kRenderAheadGuid,
//   kSkipSilenceGuid, kStartSilenceGuid, kLoopsGuid, kLongLoopGuid, kLoopFadeGuid, kEndSilenceGuid, kIgnoreTagsGuid,
//   kSkipEndGuid
//
// The XMPlay template (xsflib/xmplay/input.h) takes the same traits except kDecoderName and the GUIDs. A format with
// both plugins can define the shared traits in one struct. Both sets of traits derive from that struct. The struct can
// contain kVersion and kAbout of the XMPlay template too. The component can then pass them to DECLARE_COMPONENT_VERSION
// as its version and about text.
//
// A player whose rate depends on the set (xsflib/player/playback.h) has no rate to show before it starts: reading the
// info of a file doesn't load its libraries. foobar2000 gets the rate from the dynamic info of the decoder and from
// each chunk.

#pragma once

#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "xsflib/ascii.h"
#include "xsflib/player/playback.h"
#include "xsflib/player/render_ahead.h"
#include "xsflib/player/settings.h"
#include "xsflib/psf/plugin_tags.h"
#include "xsflib/psf/psf.h"
#include "xsflib/text.h"
#include <SDK/foobar2000.h>

namespace xsflib::foobar2000
{

// Advanced preferences entries, under Decoding > the decoder of the format. A component defines one Settings object
// before its input factory.
template <typename Traits>
class Settings
{
public:
    using Options = player::PlaybackOptions<typename Traits::Player>;

    Settings()
    {
        instance_ = this;
    }

    Settings(const Settings&) = delete;
    Settings& operator=(const Settings&) = delete;

    // The Settings object of the component.
    static Settings& Get()
    {
        return *instance_;
    }

    advconfig_branch_factory branch_{Traits::kDecoderName, Traits::kBranchGuid, advconfig_entry::guid_branch_decoding,
                                     0};
    advconfig_integer_factory default_length_{"Default length for files without a length tag (seconds)",
                                              Traits::kLengthGuid,
                                              Traits::kBranchGuid,
                                              0,
                                              Options::kDefaultLengthMs / 1000,
                                              1,
                                              24 * 3600};
    advconfig_integer_factory default_fade_{"Default fade for files without a length tag (seconds)",
                                            Traits::kFadeGuid,
                                            Traits::kBranchGuid,
                                            1,
                                            player::kDefaultFadeSeconds,
                                            0,
                                            3600};
    advconfig_string_factory fade_exponent_{"Fade curve exponent (1 = linear, 2 = square)", Traits::kFadeExponentGuid,
                                            Traits::kBranchGuid, 1.5, "2"};
    advconfig_checkbox_factory endless_{"Play endlessly (ignore lengths during playback only)", Traits::kEndlessGuid,
                                        Traits::kBranchGuid, 2, false};
    advconfig_checkbox_factory render_ahead_{"Render ahead during playback (quicker seeking; uses more CPU and memory)",
                                             Traits::kRenderAheadGuid, Traits::kBranchGuid, 3, true};

    // The settings of xsflib/player/settings.h, with their defaults.
    advconfig_checkbox_factory skip_silence_{"Skip silence at the start", Traits::kSkipSilenceGuid, Traits::kBranchGuid,
                                             4, kTrack.skip_lead};
    advconfig_integer_factory start_silence_{
        "Silence before a track (ms)", Traits::kStartSilenceGuid, Traits::kBranchGuid, 5, kTrack.start_silence_ms, 0,
        player::kMaxSilenceMs};
    advconfig_integer_factory loops_{
        "Loops (0 = as tagged)", Traits::kLoopsGuid, Traits::kBranchGuid, 6, kTrack.loops, 0, player::kMaxLoops};
    advconfig_integer_factory long_loop_{"One pass for long loops (minutes, 0 = off)",
                                         Traits::kLongLoopGuid,
                                         Traits::kBranchGuid,
                                         7,
                                         kTrack.long_loop_minutes,
                                         0,
                                         player::kMaxLongLoopMinutes};
    advconfig_integer_factory loop_fade_{"Fade length for loops (seconds, 0 = as tagged)",
                                         Traits::kLoopFadeGuid,
                                         Traits::kBranchGuid,
                                         8,
                                         kTrack.loop_fade_seconds,
                                         0,
                                         player::kMaxLoopFadeSeconds};
    advconfig_integer_factory end_silence_{
        "Silence after a track (ms)", Traits::kEndSilenceGuid, Traits::kBranchGuid, 9, kTrack.end_silence_ms, 0,
        player::kMaxSilenceMs};
    advconfig_checkbox_factory ignore_tags_{"Ignore length and fade tags", Traits::kIgnoreTagsGuid, Traits::kBranchGuid,
                                            10, kTrack.ignore_tags};
    advconfig_checkbox_factory skip_end_{"Skip silence at the end", Traits::kSkipEndGuid, Traits::kBranchGuid, 11,
                                         kTrack.skip_end};

private:
    static constexpr player::TrackSettings kTrack{};

    inline static Settings* instance_ = nullptr;
};

namespace detail
{

constexpr std::size_t kBlockFrames = 1024; // frames decoded per decode_run call

// PSF tags are UTF-8 when the file has a utf8 tag. Without one, text that isn't valid UTF-8 is read as the system code
// page on Windows and as Windows-1252 elsewhere. pfc converts "ANSI" text the same way outside Windows.
inline pfc::string8 TagText(const std::string& value, bool utf8)
{
    if (utf8 || pfc::is_valid_utf8(value.c_str()))
    {
        return pfc::string8(value.c_str());
    }

    return pfc::string8(pfc::stringcvt::string_utf8_from_ansi(value.c_str()));
}

} // namespace detail

// The foobar2000 input for the files of the format: their info, decoding and seeking, and the editing of their tags.
template <typename Traits>
class Input : public input_stubs
{
public:
    void open(service_ptr_t<file> p_filehint, const char* p_path, t_input_open_reason p_reason, abort_callback& p_abort)
    {
        path_ = p_path;
        file_ = p_filehint;
        input_open_file_helper(file_, p_path, p_reason, p_abort);
        ReadWhole(file_, data_, p_abort);

        psf::PsfFile psf;
        if (auto err = psf::ParsePsf(data_, psf, false))
        {
            throw exception_io_unsupported_format();
        }

        if (psf.version != Traits::kPsfVersion)
        {
            throw exception_io_unsupported_format();
        }

        tags_ = std::move(psf.tags);
    }

    void get_info(file_info& p_info, abort_callback& /*p_abort*/)
    {
        const bool utf8 = tags_.count("utf8") != 0;
        replaygain_info rg = p_info.get_replaygain();
        bool have_rg = false;
        for (const auto& [name, value] : tags_)
        {
            if (IsHiddenTag(name))
            {
                continue;
            }

            if (rg.set_from_meta(name.c_str(), value.c_str()))
            {
                have_rg = true;
                continue;
            }

            // A multi-line value (repeated tag lines) becomes one field value per line.
            const std::string field(psf::FieldFromTag(name));
            const auto add_line = [&p_info, &field, utf8](std::string_view line)
            {
                p_info.meta_add(field.c_str(), detail::TagText(std::string(line), utf8));
            };

            psf::ForEachTagLine(value, add_line);
        }

        if (have_rg)
        {
            p_info.set_replaygain(rg);
        }

        p_info.set_length(Duration());
        if constexpr (Playback::kSampleRate != 0)
        {
            p_info.info_set_int("samplerate", Playback::kSampleRate);
        }

        p_info.info_set_int("channels", 2);
        p_info.info_set_int("bitspersample", 16);
        p_info.info_set("encoding", "synthesized");
        p_info.info_set("codec", Traits::kName);
        if (auto it = tags_.find("volume"); it != tags_.end())
        {
            p_info.info_set((AsciiLower(Traits::kName) + "_volume").c_str(), it->second.c_str());
        }
    }

    t_filestats2 get_stats2(uint32_t f, abort_callback& a)
    {
        return file_->get_stats2_(f, a);
    }

    void decode_initialize(unsigned p_flags, abort_callback& p_abort)
    {
        // foobar2000 may restart decoding with the same input. Stop the previous worker thread first.
        ahead_.reset();
        playback_.reset();

        // The file and its libraries, read through the file system of foobar2000.
        const psf::FileReader reader = [&](const std::string& path, std::vector<uint8_t>& out) -> bool
        {
            if (path == path_)
            {
                out = data_;
                return true;
            }

            try
            {
                file::ptr f;
                filesystem::g_open_read(f, path.c_str(), p_abort);
                ReadWhole(f, out, p_abort);
                return true;
            }
            catch (const exception_aborted&)
            {
                throw;
            }
            catch (const std::exception&)
            {
                return false;
            }
        };

        // A file in an archive has a path like unpack://zip|<length>|<the path of the archive>|<its path in the
        // archive>. Its libraries are therefore also found after the last |.
        const bool in_archive = std::string_view(path_).starts_with("unpack://");
        typename Traits::Set set;
        if (auto err = Traits::LoadSet(path_, reader, set, in_archive ? "/\\|" : "/\\"))
        {
            pfc::throw_exception_with_message<exception_io_data>(err->c_str());
        }

        // Enable endless playback, snapshots and rendering ahead only during playback. Conversion and scanning require
        // a finite length and never seek. A player without snapshots ignores that option.
        const bool playing = (p_flags & input_flag_playback) != 0;
        Options options = DefaultOptions();
        options.endless = Settings<Traits>::Get().endless_.get() && playing && !(p_flags & input_flag_no_looping);
        options.snapshots = playing;

        playback_ = std::make_unique<Playback>();
        if (!playback_->Open(std::move(set), options))
        {
            pfc::throw_exception_with_message<exception_io_data>(std::string(playback_->Error()).c_str());
        }

        if (!playback_->Start())
        {
            pfc::throw_exception_with_message<exception_io_data>(std::string(playback_->Error()).c_str());
        }

        if constexpr (Playback::kSampleRate == 0)
        {
            set_rate_.rate = playback_->SampleRate();
            set_rate_.reported = false;
        }

        if (playing && Settings<Traits>::Get().render_ahead_.get())
        {
            ahead_ = std::make_unique<player::RenderAhead>(std::move(playback_));
        }

        buffer_.resize(2 * detail::kBlockFrames);
    }

    bool decode_run(audio_chunk& p_chunk, abort_callback& p_abort)
    {
        p_abort.check();
        const std::size_t n =
            ahead_ ? ahead_->Read(buffer_.data(), detail::kBlockFrames, [&] { return p_abort.is_aborting(); })
                   : playback_->Render(buffer_.data(), detail::kBlockFrames);
        if (n == 0)
        {
            p_abort.check();
            std::string error;
            if (ahead_)
            {
                error = ahead_->Error();
            }
            else if (playback_->GetPlayer().GetState() == Player::State::kError)
            {
                error = playback_->Error();
            }

            if (!error.empty())
            {
                pfc::throw_exception_with_message<exception_io_data>(error.c_str());
            }

            return false;
        }

        p_chunk.set_data_fixedpoint(buffer_.data(), n * 2 * sizeof(int16_t), SampleRate(), 2, 16,
                                    audio_chunk::channel_config_stereo);

        return true;
    }

    void decode_seek(double p_seconds, abort_callback& p_abort)
    {
        const t_uint64 target = audio_math::time_to_samples(p_seconds, SampleRate());
        if (ahead_)
        {
            ahead_->Seek(target); // decode_run waits for the audio there
            return;
        }

        if (!playback_->Seek(target, [&] { return p_abort.is_aborting(); }))
        {
            p_abort.check();
            pfc::throw_exception_with_message<exception_io_data>(std::string(playback_->Error()).c_str());
        }
    }

    bool decode_can_seek()
    {
        return true;
    }

    bool decode_get_dynamic_info([[maybe_unused]] file_info& p_out, [[maybe_unused]] double& p_timestamp_delta)
    {
        // A rate that depends on the set isn't in the info of the file.
        if constexpr (Playback::kSampleRate == 0)
        {
            if (!set_rate_.reported)
            {
                set_rate_.reported = true;
                p_out.info_set_int("samplerate", set_rate_.rate);
                p_timestamp_delta = 0;
                return true;
            }
        }

        return false;
    }

    bool decode_get_dynamic_info_track(file_info& /*p_out*/, double& /*p_timestamp_delta*/)
    {
        return false;
    }

    void decode_on_idle(abort_callback& p_abort)
    {
        file_->on_idle(p_abort);
    }

    // Rewrites the tag area with the edited tags. The program and the hidden tags (IsHiddenTag) stay as they are.
    void retag(const file_info& p_info, abort_callback& p_abort)
    {
        psf::Tags tags = HiddenTags();
        for (t_size i = 0; i < p_info.meta_get_count(); i++)
        {
            const std::string tag(psf::TagFromField(AsciiLower(p_info.meta_enum_name(i))));
            if (tag.empty() || IsHiddenTag(tag) || tag.find('=') != std::string::npos)
            {
                continue;
            }

            std::string value;
            for (t_size j = 0; j < p_info.meta_enum_value_count(i); j++)
            {
                if (j)
                {
                    value += '\n';
                }

                value += p_info.meta_enum_value(i, j);
            }

            tags[tag] = value;
        }

        const replaygain_info rg = p_info.get_replaygain();
        replaygain_info::t_text_buffer buf;
        if (rg.format_album_gain(buf))
        {
            tags["replaygain_album_gain"] = buf;
        }

        if (rg.format_album_peak(buf))
        {
            tags["replaygain_album_peak"] = buf;
        }

        if (rg.format_track_gain(buf))
        {
            tags["replaygain_track_gain"] = buf;
        }

        if (rg.format_track_peak(buf))
        {
            tags["replaygain_track_peak"] = buf;
        }

        tags["utf8"] = "1";
        WriteTags(tags, p_abort);
    }

    // Rewrites the tag area with the hidden tags alone.
    void remove_tags(abort_callback& p_abort)
    {
        WriteTags(HiddenTags(), p_abort);
    }

    static bool g_is_our_content_type(const char* /*p_content_type*/)
    {
        return false;
    }

    static bool g_is_our_path(const char* /*p_path*/, const char* p_extension)
    {
        for (const char* extension : Traits::kExtensions)
        {
            if (stricmp_utf8(p_extension, extension) == 0)
            {
                return true;
            }
        }

        return false;
    }

    static const char* g_get_name()
    {
        return Traits::kDecoderName;
    }

    static GUID g_get_guid()
    {
        return Traits::kInputGuid;
    }

private:
    using Player = typename Traits::Player;
    using Playback = player::Playback<Player>;
    using Options = player::PlaybackOptions<Player>;

    // What decoding keeps for a player whose rate depends on the set: the rate that Start settled, and whether the
    // dynamic info has given it.
    struct SetRate
    {
        int rate = 0;
        bool reported = false;
    };

    struct NoSetRate
    {
    };

    // The rate of the frames that decoding gives.
    unsigned SampleRate() const
    {
        if constexpr (Playback::kSampleRate != 0)
        {
            return Playback::kSampleRate;
        }
        else
        {
            return static_cast<unsigned>(set_rate_.rate);
        }
    }

    // Whether foobar2000 leaves the tag `name` out of the metadata: a PSF tag that isn't metadata, or one of the
    // playback tags of the format. Editing the tags leaves these unchanged. A sequence that waits for its variables
    // would go silent if removing the tags dropped them.
    static bool IsHiddenTag(std::string_view name)
    {
        return psf::IsHiddenTag(name, Traits::kPlaybackTags);
    }

    // The tags of the file that IsHiddenTag names.
    psf::Tags HiddenTags() const
    {
        psf::Tags tags;
        for (const auto& [name, value] : tags_)
        {
            if (IsHiddenTag(name))
            {
                tags[name] = value;
            }
        }

        return tags;
    }

    static void ReadWhole(file::ptr& f, std::vector<uint8_t>& out, abort_callback& abort)
    {
        f->reopen(abort);
        const t_filesize size = f->get_size_ex(abort);
        if (size > Traits::kMaxFileSize)
        {
            pfc::throw_exception_with_message<exception_io_data>(
                (std::string(Traits::kName) + " file too large").c_str());
        }

        out.resize(static_cast<std::size_t>(size));
        if (!out.empty())
        {
            f->read_object(out.data(), out.size(), abort);
        }
    }

    // The options that Advanced preferences give: the length and fade of files without a length tag, the fade curve,
    // and the settings of xsflib/player/settings.h. An exponent that isn't a plain decimal number gives the default.
    // Playback clamps one out of range.
    static Options DefaultOptions()
    {
        Settings<Traits>& settings = Settings<Traits>::Get();
        Options options;
        options.default_length_ms = static_cast<long long>(settings.default_length_.get()) * 1000;
        options.default_fade_ms = static_cast<long long>(settings.default_fade_.get()) * 1000;
        const pfc::string8 exponent = settings.fade_exponent_.get();
        options.fade_exponent = ParsePlainDecimal(exponent.c_str()).value_or(player::kDefaultFadeExponent);

        player::TrackSettings track;
        track.skip_lead = settings.skip_silence_.get();
        track.start_silence_ms = static_cast<int>(settings.start_silence_.get());
        track.loops = static_cast<int>(settings.loops_.get());
        track.long_loop_minutes = static_cast<int>(settings.long_loop_.get());
        track.loop_fade_seconds = static_cast<int>(settings.loop_fade_.get());
        track.end_silence_ms = static_cast<int>(settings.end_silence_.get());
        track.ignore_tags = settings.ignore_tags_.get();
        track.skip_end = settings.skip_end_.get();
        player::ApplyTrackSettings(track, options);

        return options;
    }

    // The duration of the file in seconds, from its tags and the options, as Playback plays it. With a length that
    // counts from the boot, the silence at the start of the sound can shorten it (see player::TagDuration).
    double Duration() const
    {
        return player::TagSeconds(tags_, DefaultOptions());
    }

    void WriteTags(const psf::Tags& tags, abort_callback& p_abort)
    {
        const auto offset = psf::TagAreaOffset(data_);
        if (!offset)
        {
            pfc::throw_exception_with_message<exception_io_data>(
                ("corrupt " + std::string(Traits::kName) + " file").c_str());
        }

        const std::string text = psf::FormatTagArea(tags);
        file_->seek(*offset, p_abort);
        file_->set_eof(p_abort);
        if (!text.empty())
        {
            file_->write_object(text.data(), text.size(), p_abort);
        }

        // Keep the copy in data_ current for a following get_info.
        data_.resize(*offset);
        data_.insert(data_.end(), text.begin(), text.end());
        tags_ = tags;
    }

    std::string path_;
    service_ptr_t<file> file_;
    std::vector<uint8_t> data_; // the file as read (its program is small for a mini file)
    psf::Tags tags_;
    std::unique_ptr<Playback> playback_;         // when decode_run renders the blocks itself
    std::unique_ptr<player::RenderAhead> ahead_; // owns the Playback while rendering ahead
    std::vector<int16_t> buffer_;

    // clang-cl follows the MSVC ABI. That ABI ignores [[no_unique_address]] and uses [[msvc::no_unique_address]].
#if defined(_MSC_VER)
    [[msvc::no_unique_address]] std::conditional_t<Playback::kSampleRate == 0, SetRate, NoSetRate> set_rate_;
#else
    [[no_unique_address]] std::conditional_t<Playback::kSampleRate == 0, SetRate, NoSetRate> set_rate_;
#endif
};

} // namespace xsflib::foobar2000
