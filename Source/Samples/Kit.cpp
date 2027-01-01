#include "Samples/Kit.h"

namespace
{
    constexpr const char* kitTag   = "THUNDERHEADKIT";
    constexpr const char* soundTag = "SOUND";
    constexpr int formatVersion = 1;

    float readValue (const juce::XmlElement& xml, const char* attribute)
    {
        const auto value = (float) xml.getDoubleAttribute (attribute, 0.0);
        return std::isfinite (value) ? value : 0.0f;
    }

    // Sets a parameter by its real value, limited to its range, and tells the host
    void setParameter (juce::AudioProcessorValueTreeState& state, const juce::String& id, float value)
    {
        if (auto* param = state.getParameter (id))
        {
            const auto range = param->getNormalisableRange().getRange();

            param->beginChangeGesture();
            param->setValueNotifyingHost (param->convertTo0to1 (range.clipValue (value)));
            param->endChangeGesture();
        }
    }
}

//==============================================================================
std::optional<Kit> Kit::load (const juce::File& file)
{
    const auto xml = juce::parseXML (file);

    if (xml == nullptr || ! xml->hasTagName (kitTag))
        return {};

    Kit kit;
    kit.name = file.getFileNameWithoutExtension();
    kit.padBank = juce::jmax (0, PadBank::names.indexOf (xml->getStringAttribute ("bank")));

    for (const auto* element : xml->getChildWithTagNameIterator (soundTag))
    {
        const int pad = element->getIntAttribute ("pad") - 1;
        const auto path = element->getStringAttribute ("path");

        if (pad < 0 || pad >= Pads::count)
            continue;

        const int bank = element->getStringAttribute ("bank") == Sounds::bankName (Sounds::bankB) ? Sounds::bankB
                                                                                                 : Sounds::bankA;
        auto& sound = kit.sounds[(size_t) Sounds::indexOf (pad, bank)];

        if (path.isNotEmpty())
            sound.file = file.getParentDirectory().getChildFile (path);   // a full path stays as it is

        sound.note   = element->getIntAttribute ("note", -1);
        sound.volume = readValue (*element, "volume");
        sound.pan    = readValue (*element, "pan");
        sound.tune   = readValue (*element, "tune");
        sound.choke  = element->getIntAttribute ("choke");
    }

    return kit;
}

bool Kit::save (const juce::File& file) const
{
    juce::XmlElement xml (kitTag);
    xml.setAttribute ("version", formatVersion);
    xml.setAttribute ("bank", PadBank::names[padBank]);

    const auto folder = file.getParentDirectory();

    for (int i = 0; i < Sounds::count; ++i)
    {
        const auto& sound = sounds[(size_t) i];
        auto* element = xml.createNewChildElement (soundTag);
        element->setAttribute ("pad", Sounds::padOf (i) + 1);
        element->setAttribute ("bank", Sounds::bankName (Sounds::bankOf (i)));

        if (sound.note >= 0)
            element->setAttribute ("note", sound.note);

        if (sound.file != juce::File())
            element->setAttribute ("path", sound.file.isAChildOf (folder) ? sound.file.getRelativePathFrom (folder)
                                                                          : sound.file.getFullPathName());

        element->setAttribute ("volume", sound.volume);
        element->setAttribute ("pan", sound.pan);
        element->setAttribute ("tune", sound.tune);
        element->setAttribute ("choke", sound.choke);
    }

    return folder.createDirectory().wasOk() && xml.writeTo (file);
}

//==============================================================================
Kit Kit::capture (juce::AudioProcessorValueTreeState& state, const SampleBank& bank)
{
    Kit kit;
    kit.name = bank.getKitName();
    kit.padBank = juce::roundToInt (getRawParameter (state, ParamID::padBank)->load());

    for (int i = 0; i < Sounds::count; ++i)
    {
        auto& sound = kit.sounds[(size_t) i];
        sound.file   = bank.getFile (i);
        sound.note   = bank.getNote (i);
        sound.volume = getRawParameter (state, soundParamID (i, ParamID::padVolume))->load();
        sound.pan    = getRawParameter (state, soundParamID (i, ParamID::padPan))->load();
        sound.tune   = getRawParameter (state, soundParamID (i, ParamID::padTune))->load();
        sound.choke  = juce::roundToInt (getRawParameter (state, soundParamID (i, ParamID::padChoke))->load());
    }

    return kit;
}

void Kit::apply (juce::AudioProcessorValueTreeState& state, SampleBank& bank) const
{
    setParameter (state, ParamID::padBank, (float) padBank);
    SampleBank::Notes notes;

    for (int i = 0; i < Sounds::count; ++i)
    {
        const auto& sound = sounds[(size_t) i];
        notes[(size_t) i] = sound.note;
        setParameter (state, soundParamID (i, ParamID::padVolume), sound.volume);
        setParameter (state, soundParamID (i, ParamID::padPan), sound.pan);
        setParameter (state, soundParamID (i, ParamID::padTune), sound.tune);
        setParameter (state, soundParamID (i, ParamID::padChoke), (float) sound.choke);

        if (sound.file != juce::File())
            bank.loadFile (i, sound.file);
        else
            bank.clearSound (i);
    }

    bank.setNotes (notes);
    bank.setKitName (name);
}

juce::File Kit::getKitsFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
               .getChildFile ("Thunderhead").getChildFile ("Kits");
}
