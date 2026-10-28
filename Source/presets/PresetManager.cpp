#include "PresetManager.h"

#include <BinaryData.h>

namespace snackverb
{
namespace
{
const juce::Identifier presetNameProperty { "presetName" };
const juce::Identifier presetIsFactoryProperty { "presetIsFactory" };

struct FactoryPreset
{
    PresetInfo info;
    int order = 0;
    std::unique_ptr<juce::XmlElement> xml;
};

const std::vector<FactoryPreset>& factoryPresets()
{
    static const auto presets = [] {
        std::vector<FactoryPreset> list;
        for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
        {
            int size = 0;
            const auto* data = BinaryData::getNamedResource (BinaryData::namedResourceList[i], size);
            auto xml = juce::parseXML (juce::String::fromUTF8 (data, size));
            if (xml == nullptr || ! xml->hasTagName (PresetManager::rootTag))
                continue;
            FactoryPreset p;
            p.info.name = xml->getStringAttribute ("name");
            p.info.category = xml->getStringAttribute ("category");
            p.info.isFactory = true;
            p.order = xml->getIntAttribute ("order", 1000);
            p.xml = std::move (xml);
            list.push_back (std::move (p));
        }
        std::sort (list.begin(), list.end(), [] (const auto& a, const auto& b) { return a.order < b.order; });
        return list;
    }();
    return presets;
}
} // namespace

PresetManager::PresetManager (juce::AudioProcessorValueTreeState& state, juce::File userPresetDirectory)
    : apvts (state), userDirectory (std::move (userPresetDirectory))
{
    markCurrentAsClean();
}

juce::File PresetManager::defaultUserDirectory()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
        .getChildFile ("SnackVerb")
        .getChildFile ("Presets");
}

juce::Array<PresetInfo> PresetManager::getFactoryPresets() const
{
    juce::Array<PresetInfo> result;
    for (const auto& p : factoryPresets())
        result.add (p.info);
    return result;
}

juce::Array<PresetInfo> PresetManager::getUserPresets() const
{
    juce::Array<PresetInfo> result;
    if (! userDirectory.isDirectory())
        return result;

    for (const auto& file : userDirectory.findChildFiles (juce::File::findFiles, false, juce::String ("*") + fileExtension))
    {
        auto xml = juce::parseXML (file);
        if (xml == nullptr || ! xml->hasTagName (rootTag))
            continue;
        PresetInfo info;
        info.name = xml->getStringAttribute ("name", file.getFileNameWithoutExtension());
        info.category = xml->getStringAttribute ("category", "User");
        info.file = file;
        result.add (info);
    }
    std::sort (result.begin(), result.end(), [] (const auto& a, const auto& b) {
        return a.name.compareNatural (b.name) < 0;
    });
    return result;
}

juce::Array<PresetInfo> PresetManager::getAllPresets() const
{
    auto all = getFactoryPresets();
    all.addArray (getUserPresets());
    return all;
}

bool PresetManager::loadFactoryPreset (const juce::String& name)
{
    for (const auto& p : factoryPresets())
        if (p.info.name == name && applyPresetXml (*p.xml))
        {
            setCurrentPreset (name, true);
            return true;
        }
    return false;
}

bool PresetManager::loadUserPreset (const juce::String& name)
{
    for (const auto& p : getUserPresets())
        if (p.name == name)
            return loadPresetFile (p.file);
    return false;
}

bool PresetManager::loadPresetFile (const juce::File& file)
{
    auto xml = juce::parseXML (file);
    return xml != nullptr && applyPresetXml (*xml);
}

bool PresetManager::loadPreset (const PresetInfo& preset)
{
    return preset.isFactory ? loadFactoryPreset (preset.name) : loadPresetFile (preset.file);
}

bool PresetManager::loadNext() { return loadByIndexOffset (1); }
bool PresetManager::loadPrevious() { return loadByIndexOffset (-1); }

bool PresetManager::loadByIndexOffset (int offset)
{
    const auto all = getAllPresets();
    if (all.isEmpty())
        return false;
    const auto current = getCurrentPresetName();
    int index = -1;
    for (int i = 0; i < all.size(); ++i)
        if (all[i].name == current)
        {
            index = i;
            break;
        }
    const auto next = index < 0 ? (offset > 0 ? 0 : all.size() - 1) : (index + offset + all.size()) % all.size();
    return loadPreset (all[next]);
}

juce::Result PresetManager::saveUserPreset (const juce::String& name)
{
    const auto trimmed = name.trim();
    if (trimmed.isEmpty())
        return juce::Result::fail ("Preset name is empty");
    if (! userDirectory.isDirectory())
        if (auto r = userDirectory.createDirectory(); r.failed())
            return r;
    return savePresetFile (userPresetFile (trimmed), trimmed);
}

juce::Result PresetManager::savePresetFile (const juce::File& file, const juce::String& name)
{
    auto xml = createPresetXml (name);
    if (! xml->writeTo (file))
        return juce::Result::fail ("Could not write " + file.getFullPathName());
    setCurrentPreset (name, false);
    return juce::Result::ok();
}

bool PresetManager::deleteUserPreset (const juce::String& name)
{
    for (const auto& p : getUserPresets())
        if (p.name == name)
            return p.file.deleteFile();
    return false;
}

bool PresetManager::userPresetExists (const juce::String& name) const
{
    for (const auto& p : getUserPresets())
        if (p.name == name)
            return true;
    return false;
}

juce::String PresetManager::getCurrentPresetName() const
{
    return apvts.state.getProperty (presetNameProperty).toString();
}

bool PresetManager::isCurrentPresetFactory() const
{
    return static_cast<bool> (apvts.state.getProperty (presetIsFactoryProperty, true));
}

void PresetManager::setCurrentPreset (const juce::String& name, bool isFactory)
{
    apvts.state.setProperty (presetNameProperty, name, nullptr);
    apvts.state.setProperty (presetIsFactoryProperty, isFactory, nullptr);
    markCurrentAsClean();
}

void PresetManager::markCurrentAsClean()
{
    cleanValues.clear();
    for (auto* p : apvts.processor.getParameters())
        cleanValues.push_back (p->getValue());
}

bool PresetManager::isCurrentPresetModified() const
{
    const auto& params = apvts.processor.getParameters();
    if (static_cast<std::size_t> (params.size()) != cleanValues.size())
        return false;
    for (int i = 0; i < params.size(); ++i)
        if (std::abs (params[i]->getValue() - cleanValues[static_cast<std::size_t> (i)]) > 1.0e-4f)
            return true;
    return false;
}

juce::File PresetManager::userPresetFile (const juce::String& name) const
{
    return userDirectory.getChildFile (juce::File::createLegalFileName (name) + fileExtension);
}

std::unique_ptr<juce::XmlElement> PresetManager::createPresetXml (const juce::String& name) const
{
    auto xml = std::make_unique<juce::XmlElement> (rootTag);
    xml->setAttribute ("name", name);
    xml->setAttribute ("category", "User");
    xml->setAttribute ("version", formatVersion);
    for (auto* p : apvts.processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            auto* e = xml->createNewChildElement ("Param");
            e->setAttribute ("id", ranged->getParameterID());
            e->setAttribute ("value", ranged->convertFrom0to1 (ranged->getValue()));
        }
    return xml;
}

bool PresetManager::applyPresetXml (const juce::XmlElement& xml)
{
    if (! xml.hasTagName (rootTag))
        return false;

    // Parameters missing from the preset (e.g. added in a later version) go to their defaults.
    for (auto* p : apvts.processor.getParameters())
    {
        auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p);
        if (ranged == nullptr)
            continue;
        auto normalised = ranged->getDefaultValue();
        for (auto* e : xml.getChildWithTagNameIterator ("Param"))
            if (e->getStringAttribute ("id") == ranged->getParameterID())
            {
                normalised = ranged->convertTo0to1 (static_cast<float> (e->getDoubleAttribute ("value")));
                break;
            }
        ranged->beginChangeGesture();
        ranged->setValueNotifyingHost (normalised);
        ranged->endChangeGesture();
    }
    setCurrentPreset (xml.getStringAttribute ("name"), false);
    return true;
}
} // namespace snackverb
