#!/usr/bin/env python3
"""P006: narrow, pinned JUCE VST3 automation adaptation for this no-MIDI stereo effect."""
import pathlib, subprocess, sys
root=pathlib.Path(sys.argv[1])
expected="29396c22c93392d6738e021b83196283d6e4d850"
if subprocess.check_output(["git","-C",str(root),"rev-parse","HEAD"],text=True).strip()!=expected:
    raise SystemExit("Unreviewed JUCE revision")
p=root/"modules/juce_audio_plugin_client/juce_audio_plugin_client_VST3.cpp"
s=p.read_text(encoding="utf-8")
marker="// 125A_P020_LINEAR_SCHEDULE"
if marker in s:
    print("P020 patch already applied");sys.exit(0)
if any(m in s for m in ("// 125A_P006_OFFSET_SCHEDULE", "// 125A_P007_LINEAR_SCHEDULE", "// 125A_P008_LINEAR_SCHEDULE", "// 125A_P010_LINEAR_SCHEDULE", "// 125A_P011_LINEAR_SCHEDULE", "// 125A_P012_LINEAR_SCHEDULE", "// 125A_P013_LINEAR_SCHEDULE", "// 125A_P016_LINEAR_SCHEDULE", "// 125A_P018_LINEAR_SCHEDULE")):
    raise SystemExit("P006-patched checkout; use a clean pinned JUCE tree")
def replace_once(a,b):
    global s
    if s.count(a)!=1: raise SystemExit("P006 source anchor mismatch: "+a[:80])
    s=s.replace(a,b,1)
# A bounded queue cursor per parameter. Validate the entire immutable host queue
# before delivering any point. No audio data allocation or queue sorting.
code=r"""
    // 125A_P020_LINEAR_SCHEDULE — VST3 linear curves including implicit point at -1.
    struct OffsetSchedule
    {
        struct Cursor
        {
            Vst::IParamValueQueue* queue = nullptr;
            AudioProcessorParameter* param = nullptr;
            Steinberg::int32 count = 0, index = 0, offset = 0;
            Steinberg::int32 previousOffset = -1;
            double previousValue = 0, value = 0;
        };
        Cursor cursors[128] {};
        int used = 0;
        AudioProcessor* processor = nullptr;
        uint64_t revision = 1;
        struct Group
        {
            AudioProcessor* p;
            bool acquired;
            Group (AudioProcessor* proc, uint64_t rev) noexcept : p (proc), acquired (p != nullptr && zpBeginAutomationGroup (*p, rev)) {}
            ~Group() { if (acquired) zpEndAutomationGroup (*p); }
        };
        struct Pending { AudioProcessorParameter* param = nullptr; float value = 0; };
        bool apply (Pending* pending, int count)
        {
            if (used == 0) return true;
            Group group (processor, revision);
            if (! group.acquired)
            {
                // A recall superseded this entire host queue. Never rebind it to the new state.
                used = 0;
                return true;
            }
            for (int i = 0; i < count; ++i)
                if (pending[i].param != nullptr)
                    // Stock Float/Choice/Bool setValue writes their atomic value
                    // and calls only their empty valueChanged override. Host-originated
                    // automation must not invoke message-thread listeners per sample.
                    pending[i].param->setValue (pending[i].value);
            return true;
        }

        bool initialise (Vst::IParameterChanges* changes, int frames, JuceVST3Component& owner)
        {
            processor = owner.pluginInstance;
            revision = zpRecallRevision (*processor); // before any host queue virtual call
            if (frames < 0) return false;
            if (changes == nullptr) return true;
            const auto num = changes->getParameterCount();
            if (num < 0 || num > 128) return false;
            for (int q = 0; q < num; ++q)
            {
                auto* queue = changes->getParameterData (q);
                if (queue == nullptr) return false;
                const auto count = queue->getPointCount();
                if (count < 0 || count > jmax (1, frames)) return false;
                if (count == 0) continue;
                const auto id = queue->getParameterId();
                for (int k = 0; k < used; ++k)
                    if (cursors[k].queue->getParameterId() == id) return false;
                auto& c = cursors[used++];
                c.queue = queue;
                c.param = owner.comPluginInstance->getParamForVSTParamID (id);
                c.count = count;
                c.previousValue = c.param != nullptr ? double (c.param->getValue()) : 0.0;
                Steinberg::int32 previous = -1;
                for (int i = 0; i < count; ++i)
                {
                    Steinberg::int32 offset = 0;
                    double value = 0;
                    if (queue->getPoint (i, offset, value) != kResultTrue
                        || offset < 0 || offset >= jmax (1, frames)
                        || offset <= previous || !std::isfinite (value) || value < 0 || value > 1)
                        return false;
                    previous = offset;
                    if (i == 0) { c.offset = offset; c.value = value; }
                }
            }
            return true;
        }

        // All queues have been validated above, and are immutable during process().
        bool deliver (int position)
        {
            Pending pending[128] {};
            int count = 0;
            for (int i = 0; i < used; ++i)
            {
                auto& c = cursors[i];
                if (c.index >= c.count) continue;
                if (c.offset < position) return false;
                if (c.offset == position)
                {
                    if (c.param != nullptr)
                        pending[count++] = { c.param, (float) c.value };
                    c.previousOffset = c.offset;
                    c.previousValue = c.value;
                    ++c.index;
                    if (c.index < c.count
                        && c.queue->getPoint (c.index, c.offset, c.value) != kResultTrue)
                        return false;
                }
                else if (c.param != nullptr && c.previousValue != c.value)
                {
                    const auto t = double (position - c.previousOffset) / double (c.offset - c.previousOffset);
                    const auto y = c.previousValue + t * (c.value - c.previousValue);
                    pending[count++] = { c.param, (float) y };
                }
            }
            // No host queue virtual calls under the writer gate.
            return apply (pending, count);
        }
        int nextOffset (int position, int frames) const
        {
            auto next = frames;
            for (int i = 0; i < used; ++i)
            {
                const auto& c = cursors[i];
                if (c.index < c.count)
                {
                    next = jmin (next, (int) c.offset);
                    if (c.param != nullptr && c.previousValue != c.value)
                        next = jmin (next, position + 1);
                }
            }
            return next;
        }
        bool finishSuspended()
        {
            Pending pending[128] {};
            int count = 0;
            for (int i = 0; i < used; ++i)
            {
                auto& c = cursors[i];
                Steinberg::int32 offset = 0;
                double value = 0;
                if (c.queue->getPoint (c.count - 1, offset, value) != kResultTrue) return false;
                if (c.param != nullptr) pending[count++] = { c.param, (float) value };
            }
            return apply (pending, count);
        }
    };

"""
replace_once("    tresult PLUGIN_API process (Vst::ProcessData& data) override\n",code+"    tresult PLUGIN_API process (Vst::ProcessData& data) override\n")
replace_once("        if (data.inputParameterChanges != nullptr)\n            processParameterChanges (*data.inputParameterChanges);", """        OffsetSchedule schedule;
        if (! schedule.initialise (data.inputParameterChanges, data.numSamples, *this))
            return kResultFalse;
        if (data.numSamples == 0 && ! schedule.deliver (0))
            return kResultFalse;""")
replace_once("            if      (processSetup.symbolicSampleSize == Vst::kSample32) processAudio<float>  (data);\n            else if (processSetup.symbolicSampleSize == Vst::kSample64) processAudio<double> (data);\n            else jassertfalse;", """            if (processSetup.symbolicSampleSize == Vst::kSample32)
            {
                if (! processAudio<float> (data, schedule)) return kResultFalse;
            }
            else if (processSetup.symbolicSampleSize == Vst::kSample64)
            {
                if (! processAudio<double> (data, schedule)) return kResultFalse;
            }
            else return kResultFalse;""")
replace_once("    void processAudio (Vst::ProcessData& data)", "    bool processAudio (Vst::ProcessData& data, OffsetSchedule& schedule)")
replace_once("""                if (pluginInstance->getBypassParameter() == nullptr && comPluginInstance->getBypassParameter()->getValue() >= 0.5f)
                    pluginInstance->processBlockBypassed (buffer, midiBuffer);
                else
                    pluginInstance->processBlock (buffer, midiBuffer);""","""                // This patch is used ONLY for the fixed stereo, no-MIDI Z-Plane effect.
                if (buffer.getNumChannels() > 2)
                    return false;
                if (buffer.getNumSamples() == 0 || schedule.used == 0)
                {
                    if (pluginInstance->getBypassParameter() == nullptr && comPluginInstance->getBypassParameter()->getValue() >= 0.5f)
                        pluginInstance->processBlockBypassed (buffer, midiBuffer);
                    else
                        pluginInstance->processBlock (buffer, midiBuffer);
                }
                else
                {
                    int position = 0;
                    const int frames = buffer.getNumSamples();
                    while (position < frames)
                    {
                        if (! schedule.deliver (position)) return false;
                        const int end = schedule.nextOffset (position, frames);
                        if (end <= position || end > frames) return false;
                        // JUCE's externally-backed AudioBuffer uses 32 inline channel
                        // pointers. Our maximum two channels cannot allocate here.
                        AudioBuffer<FloatType> slice (buffer.getArrayOfWritePointers(),
                                                      buffer.getNumChannels(), position, end - position);
                        if (pluginInstance->getBypassParameter() == nullptr && comPluginInstance->getBypassParameter()->getValue() >= 0.5f)
                            pluginInstance->processBlockBypassed (slice, midiBuffer);
                        else
                            pluginInstance->processBlock (slice, midiBuffer);
                        if (! zpRenderSucceeded (*pluginInstance))\n                        {\n                            buffer.clear();\n                            (void) schedule.finishSuspended();\n                            return false;\n                        }\n                        position = end;
                    }
                }\n                if (! zpRenderSucceeded (*pluginInstance)) { buffer.clear(); return false; }""")
replace_once("""            jassert (midiBuffer.getNumEvents() <= numMidiEventsComingIn);
           #endif
        }
    }

    //==============================================================================
    Steinberg::uint32 PLUGIN_API getProcessContextRequirements() override""","""            jassert (midiBuffer.getNumEvents() <= numMidiEventsComingIn);
           #endif
        }
        return true;
    }

    //==============================================================================
    Steinberg::uint32 PLUGIN_API getProcessContextRequirements() override""")
replace_once("""            if (pluginInstance->isSuspended())
            {
                buffer.clear();
            }""","""            if (pluginInstance->isSuspended())
            {
                buffer.clear();
                if (! schedule.finishSuspended()) return false;
            }""")
# P008: bounded, truthful state reader for the product's own bypass parameter.
replace_once("namespace juce\n{\n\nusing namespace Steinberg;", "namespace juce\n{\n\nbool zpRestoreValidatedState (AudioProcessor&, const void*, int);\nbool zpPrepared (AudioProcessor&) noexcept;\nbool zpSupportsRate (double) noexcept;\nbool zpProcessingTransition (AudioProcessor&, bool) noexcept;\nbool zpRenderSucceeded (AudioProcessor&) noexcept;\nuint64_t zpRecallRevision (AudioProcessor&) noexcept;\nbool zpBeginAutomationGroup (AudioProcessor&, uint64_t) noexcept;\nvoid zpEndAutomationGroup (AudioProcessor&) noexcept;\n\nusing namespace Steinberg;")
start=s.index("    void setStateInformation (const void* data, int sizeAsInt)\n")
end=s.index("    //==============================================================================\n",start)
s=s[:start]+r"""    bool setStateInformation (const void* data, int sizeAsInt)
    {
        if (data == nullptr || sizeAsInt <= 0 || sizeAsInt > 1024 * 1024)
            return false;
        bool unusedState = false;
        auto& flagToSet = juceVST3EditController != nullptr ? juceVST3EditController->inSetState : unusedState;
        const ScopedValueSetter<bool> scope (flagToSet, true);
        auto size = (size_t) sizeAsInt;
        const auto* buffer = static_cast<const char*> (data);
        const auto magicSize = std::strlen (kJucePrivateDataIdentifier);
        if (size >= magicSize && std::memcmp (buffer + size - magicSize, kJucePrivateDataIdentifier, magicSize) == 0)
        {
            // This effect has a real bypass parameter, so JUCE's own trailer must be empty.
            // Reject forged length fields before subtracting or dereferencing them.
            if (size < magicSize + 2 * sizeof (uint64)) return false;
            uint64 privateSize = 0, reserved = 0;
            std::memcpy (&privateSize, buffer + size - magicSize - sizeof (uint64), sizeof (uint64));
            std::memcpy (&reserved, buffer + size - magicSize - 2 * sizeof (uint64), sizeof (uint64));
            if (privateSize != 0 || reserved != 0) return false;
            size -= magicSize + 2 * sizeof (uint64);
        }
        return size > 0 && zpRestoreValidatedState (*pluginInstance, data, static_cast<int> (size));
    }

"""+s[end:]
# Use one bounded stream reader for both sizeable and unknown streams. It
# handles short reads at the correct offset and fails closed on malformed data.
start=s.index("    bool readFromMemoryStream (IBStream* state)\n")
end=s.index("    bool readVst2State (IBStream* state)\n",start)
s=s[:start]+r"""    bool readFromMemoryStream (IBStream* state)
    {
        return readFromUnknownStream (state);
    }

    bool readFromUnknownStream (IBStream* state)
    {
        constexpr size_t limit = 1024 * 1024;
        MemoryOutputStream allData;
        char buffer[4096];
        for (;;)
        {
            Steinberg::int32 bytesRead = 0;
            const auto status = state->read (buffer, sizeof (buffer), &bytesRead);
            if (bytesRead < 0 || bytesRead > (Steinberg::int32) sizeof (buffer)) return false;
            if (status != kResultTrue && status != kResultFalse) return false;
            if (bytesRead == 0) break;
            if (allData.getDataSize() + (size_t) bytesRead > limit) return false;
            if (! allData.write (buffer, (size_t) bytesRead)) return false;
            if (status == kResultFalse) break;
        }
        const auto bytes = allData.getDataSize();
        return bytes > 0 && setStateInformation (allData.getData(), (int) bytes);
    }

"""+s[end:]
replace_once("            setStateInformation (vst2State->chunk.data(), (int) vst2State->chunk.size());\n            return true;", "            return setStateInformation (vst2State->chunk.data(), (int) vst2State->chunk.size());")
replace_once("        if (seekToBeginningOfStream() && ! detail::PluginUtilities::getHostType().isFruityLoops() && readFromMemoryStream (state))\n            return kResultTrue;\n\n", "")
# An empty product snapshot signals a bounded capture failure, not a valid JUCE trailer.
replace_once("        pluginInstance->getStateInformation (destData);\n", "        pluginInstance->getStateInformation (destData);\n        if (destData.isEmpty()) return;\n")
# Correct IBStream success semantics: successful partial write is failure.
replace_once("        return state->write (mem.getData(), (Steinberg::int32) mem.getSize());", """        Steinberg::int32 written = 0;
        const auto expected = static_cast<Steinberg::int32> (mem.getSize());
        const auto status = state->write (mem.getData(), expected, &written);
        return status == kResultTrue && written == expected ? kResultTrue : kResultFalse;""")
# Preserve JUCE's lifecycle ownership protocol but never wait in audio.
# Contended lifecycle transitions follow the existing suspended-output contract.
replace_once("            const ScopedLock sl (pluginInstance->getCallbackLock());", """            const ScopedTryLock sl (pluginInstance->getCallbackLock());
            if (! sl.isLocked())
            {
                buffer.clear();
                // Consume only the final valid values; the DSP is not accessed
                // while another thread owns its callback/lifecycle lock.
                return schedule.finishSuspended();
            }""")

# P016: reject failed preparation and keep FL's ownership protocol without
# blocking the callback. A rejected FL callback explicitly fails and writes
# silence directly to the host-owned outputs; no mapper/lifecycle state touched.
replace_once("        const auto willBeActive = (state != 0);", "        auto willBeActive = (state != 0);")
replace_once("            preparePlugin (sampleRate, bufferSize, CallPrepareToPlay::yes);",
"""            preparePlugin (sampleRate, bufferSize, CallPrepareToPlay::yes);
            if (! zpPrepared (*pluginInstance)) { willBeActive = false; return kResultFalse; }""")
replace_once("""    tresult PLUGIN_API process (Vst::ProcessData& data) override
    {
        const FLStudioDIYSpecificationEnforcementLock lock (flStudioDIYSpecificationEnforcementMutex);""",
"""    tresult PLUGIN_API process (Vst::ProcessData& data) override
    {
        const FLStudioDIYSpecificationEnforcementLock lock (flStudioDIYSpecificationEnforcementMutex, true);
        if (! lock.acquired())
        {
            if (data.numSamples > 0 && data.outputs != nullptr)
                for (int i = 0; i < data.numOutputs; ++i)
                {
                    auto& bus = data.outputs[i];
                    for (int ch = 0; ch < bus.numChannels; ++ch)
                    {
                        if (data.symbolicSampleSize == Vst::kSample32 && bus.channelBuffers32 != nullptr && bus.channelBuffers32[ch] != nullptr)
                            zeromem (bus.channelBuffers32[ch], size_t (data.numSamples) * sizeof (float));
                        else if (data.symbolicSampleSize == Vst::kSample64 && bus.channelBuffers64 != nullptr && bus.channelBuffers64[ch] != nullptr)
                            zeromem (bus.channelBuffers64[ch], size_t (data.numSamples) * sizeof (double));
                    }
                }
            return kResultFalse;
        }""")
replace_once("""        explicit FLStudioDIYSpecificationEnforcementLock (CriticalSection& mutex)
        {
            static const auto lockRequired = PluginHostType().isFruityLoops();

            if (lockRequired)
                lock.emplace (mutex);
        }

    private:
        std::optional<ScopedLock> lock;""",
"""        explicit FLStudioDIYSpecificationEnforcementLock (CriticalSection& mutex, bool nonblocking = false)
        {
            static const auto lockRequired = PluginHostType().isFruityLoops();
            if (lockRequired)
            {
                if (nonblocking) trial.emplace (mutex);
                else lock.emplace (mutex);
            }
        }
        bool acquired() const noexcept { return ! trial.has_value() || trial->isLocked(); }

    private:
        std::optional<ScopedLock> lock;
        std::optional<ScopedTryLock> trial;""")
# Per pinned Steinberg IEditController::setParamNormalized contract, a host
# controller display update is not a processor write. Audio changes arrive
# through IParameterChanges (including zero-frame flush). GUI gestures
# already write their own processor parameters and notify the host.
replace_once("""                if (! owner.vst3IsPlaying)
                    setValueAndNotifyIfChanged (param, (float) v);""",
"""                // P016: controller-only feedback; never overwrite audio automation.""")

# P018: negotiate the explicitly supported rate before changing any setup,
# remapper, precision or activation state. Preserve previous valid setup.
replace_once("""    tresult PLUGIN_API setupProcessing (Vst::ProcessSetup& newSetup) override
    {
        ScopedInSetupProcessingSetter""",
"""    tresult PLUGIN_API setupProcessing (Vst::ProcessSetup& newSetup) override
    {
        if (! zpSupportsRate (newSetup.sampleRate)) return kResultFalse;
        ScopedInSetupProcessingSetter""")
# P020: report failed reset/start and allow retry without losing session.
replace_once("""    tresult PLUGIN_API setProcessing (TBool state) override
    {
        if (! state)
            getPluginInstance().reset();

        return kResultTrue;
    }""", """    tresult PLUGIN_API setProcessing (TBool state) override
    {
        return zpProcessingTransition (getPluginInstance(), state != 0) ? kResultTrue : kResultFalse;
    }""")
p.write_text(s,encoding="utf-8")
print("P018 rate negotiation and P016 safety/controller/FL patch applied")
