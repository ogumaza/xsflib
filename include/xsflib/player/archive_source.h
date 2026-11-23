// SPDX-License-Identifier: MIT

// The sound source of archive mode: one sequence of a sound archive, played on a model of the sound library of a
// console. Archive mode takes the same steps on every console. The source checks the set and finds the files of the
// archive in it, loads the archive, starts the model and then the sequence, and then runs the model a frame at a time
// until the sequence ends.
//
// Some models also take snapshots. A Traits class gives the steps of each console, and the words of every message:
//
//   using Set                  the loaded set of the format
//   using Prepared             what Prepare finds in the set for the later steps: the descriptor, files and sound
//   using Archive              the sound archive of the console
//   using Model                the model of the sound library of the console
//   kKeepArchive               true to load the archive at the first start and keep it for later starts
//   Prepare(set, prepared)     checks the set: its archive descriptor, the files, any DSP code and the sound, in the
//                              order of the console. Returns the error, or nothing.
//   LoadArchive(set, prepared, archive)
//                              sets `archive` from the files of the set. Returns the error, or nothing. It may throw.
//   MakeModel(prepared, archive)
//                              returns the model. The model may hold `archive`.
//   StartModel(model, archive, prepared)
//                              starts the model. Returns the error, or nothing.
//   StartSequence(model, set, prepared)
//                              starts the sequence. Returns the error, or nothing.
//   RunFrame(model, out)       runs one frame, adds its samples to `out`, and returns false once the model fails
//   Busy(model)                false once the sequence has ended and nothing sounds
//
// and, for a model that takes snapshots:
//
//   using Snapshot             the snapshot of the model
//   Save(model, previous)      returns a snapshot. `previous` is null or an earlier snapshot. The new snapshot may
//                              share what hasn't changed with it.
//   Restore(model, snapshot)   returns the model to `snapshot`. It may throw for a snapshot it can't return to.
//
// and, for a model that makes samples while it starts, such as an emulated DSP whose firmware boots:
//
//   Drain(model, out)          adds those samples to `out`. Start calls it once the sound has started. A snapshot taken
//                              then doesn't contain them. The output of the player does.

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace xsflib::player
{

// A model that takes snapshots.
template <typename Traits>
concept TakesSnapshots = requires { typename Traits::Snapshot; };

template <typename Traits>
class ArchiveSource
{
public:
    using Set = typename Traits::Set;
    using Archive = typename Traits::Archive;
    using Model = typename Traits::Model;

    // Starts the sound of the set on a new model, and adds the samples that the model made while it started to `out`.
    // Returns the error, or nothing. A failed check of the set leaves the model of the last start as it was. The
    // archive is loaded again at each start. With kKeepArchive, the archive of the first start is kept instead.
    std::optional<std::string> Start(Set& set, std::vector<int16_t>& out)
    {
        typename Traits::Prepared prepared;
        if (std::optional<std::string> error = Traits::Prepare(set, prepared))
        {
            return error;
        }

        // The model may hold the archive. The model therefore goes first.
        model_.reset();
        if (!Traits::kKeepArchive || !archive_)
        {
            archive_.reset();
            if (std::optional<std::string> error = Traits::LoadArchive(set, prepared, archive_))
            {
                archive_.reset();
                return error;
            }
        }

        model_ = Traits::MakeModel(prepared, *archive_);
        if (std::optional<std::string> error = Traits::StartModel(*model_, *archive_, prepared))
        {
            return error;
        }

        if (std::optional<std::string> error = Traits::StartSequence(*model_, set, prepared))
        {
            return error;
        }

        if constexpr (requires { Traits::Drain(*model_, out); })
        {
            Traits::Drain(*model_, out);
        }

        return std::nullopt;
    }

    // Runs one frame and adds its samples to `out`. Returns false once the model fails, or before any start.
    bool RunFrame(std::vector<int16_t>& out)
    {
        return model_ && Traits::RunFrame(*model_, out);
    }

    // False once the sequence has ended and nothing sounds, or before any start.
    bool Busy() const
    {
        return model_ && Traits::Busy(*model_);
    }

    // Takes a snapshot of the model between frames, after a start. The samples already added are no part of it. Only a
    // model that takes snapshots has these two. They're templates. The traits of a console without snapshots then
    // require no Snapshot type.
    template <typename T = Traits>
        requires TakesSnapshots<T>
    std::shared_ptr<typename T::Snapshot> Save(const typename T::Snapshot* previous) const
    {
        return std::make_shared<typename T::Snapshot>(T::Save(*model_, previous));
    }

    // Returns the model to a snapshot that it took after its current start.
    template <typename T = Traits>
        requires TakesSnapshots<T>
    void Restore(const typename T::Snapshot& snapshot)
    {
        T::Restore(*model_, snapshot);
    }

    // The model, or nullptr before any start.
    Model* GetModel()
    {
        return model_.get();
    }

private:
    // The model may hold the archive. The archive is declared first. It is then destroyed after the model.
    std::optional<Archive> archive_;
    std::unique_ptr<Model> model_;
};

} // namespace xsflib::player
