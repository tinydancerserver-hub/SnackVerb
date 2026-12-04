#include "PresetManager.h"

#include "Parameters.h"

#include <SnackVerbData.h>

namespace sv
{
namespace
{
constexpr int presetFormatVersion = 1;

bool sameName (const juce::String& a, const juce::String& b) { return a.compareIgnoreCase (b) == 0; }
} // namespace

PresetManager::PresetManager (juce::AudioProcessorValueTreeState& state) : apvts (state), userFolder (defaultUserFolder())
{
    for (int i = 0; i < SnackVerbData::namedResourceListSize; ++i)
    {
        const auto* original = SnackVerbData::getNamedResourceOriginalFilename (SnackVerbData::namedResourceList[i]);
        if (original == nullptr || ! juce::String (original).endsWithIgnoreCase (".xml"))
            continue;

        int size = 0;
        const auto* data = SnackVerbData::getNamedResource (SnackVerbData::namedResourceList[i], size);
        if (auto xml = juce::parseXML (juce::String::fromUTF8 (data, size)))
            if (auto p = parse (*xml))
            {
                p->factory = true;
                factory.push_back (std::move (*p));
            }
    }
    // Factory order: by category, then by name.
    std::stable_sort (factory.begin(), factory.end(), [] (const Preset& a, const Preset& b) {
        return a.category == b.category ? a.name.compareNatural (b.name) < 0 : a.category.compareNatural (b.category) < 0;
    });
    refresh();
}

juce::File PresetManager::defaultUserFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("SnackVerb").getChildFile ("Presets");
}

void PresetManager::setUserFolder (const juce::File& folder)
{
    userFolder = folder;
    refresh();
}

void PresetManager::refresh()
{
    const auto current = currentName;
    presets = factory;

    std::vector<Preset> user;
    if (userFolder.isDirectory())
        for (const auto& f : userFolder.findChildFiles (juce::File::findFiles, false, juce::String ("*") + fileExtension))
            if (auto xml = juce::parseXML (f))
                if (auto p = parse (*xml))
                {
                    p->factory = false;
                    p->file = f;
                    user.push_back (std::move (*p));
                }
    std::sort (user.begin(), user.end(), [] (const Preset& a, const Preset& b) { return a.name.compareNatural (b.name) < 0; });
    for (auto& p : user)
        presets.push_back (std::move (p));

    currentIndex = indexOf (current);
}

std::optional<PresetManager::Preset> PresetManager::parse (const juce::XmlElement& xml)
{
    if (! xml.hasTagName ("SnackVerbPreset"))
        return std::nullopt;
    Preset p;
    p.name = xml.getStringAttribute ("name").trim();
    p.category = xml.getStringAttribute ("category", "User").trim();
    if (p.name.isEmpty())
        return std::nullopt;
    for (const auto* param : xml.getChildWithTagNameIterator ("Param"))
    {
        const auto id = param->getStringAttribute ("id");
        if (params::allIds().contains (id))
            p.values[id] = float (param->getDoubleAttribute ("value"));
    }
    return p;
}

std::unique_ptr<juce::XmlElement> PresetManager::toXml (const juce::String& name, const juce::String& category) const
{
    auto xml = std::make_unique<juce::XmlElement> ("SnackVerbPreset");
    xml->setAttribute ("name", name);
    xml->setAttribute ("category", category);
    xml->setAttribute ("version", presetFormatVersion);
    for (const auto& [id, value] : captureCurrent())
    {
        auto* e = xml->createNewChildElement ("Param");
        e->setAttribute ("id", id);
        e->setAttribute ("value", value);
    }
    return xml;
}

std::map<juce::String, float> PresetManager::captureCurrent() const
{
    std::map<juce::String, float> v;
    for (const auto& id : params::allIds())
        if (auto* p = apvts.getParameter (id))
            v[id] = p->convertFrom0to1 (p->getValue());
    return v;
}

void PresetManager::apply (const Preset& preset)
{
    for (const auto& id : params::allIds())
    {
        if (mixLock && id == params::id::mix)
            continue;
        auto* p = apvts.getParameter (id);
        if (p == nullptr)
            continue;
        const auto it = preset.values.find (id);
        const float normalised = it != preset.values.end() ? p->convertTo0to1 (it->second) : p->getDefaultValue();
        if (std::abs (normalised - p->getValue()) > 1.0e-6f)
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (normalised);
            p->endChangeGesture();
        }
    }
    currentName = preset.name;
    loadedValues = captureCurrent();
}

int PresetManager::indexOf (const juce::String& name) const
{
    for (size_t i = 0; i < presets.size(); ++i)
        if (sameName (presets[i].name, name))
            return int (i);
    return -1;
}

bool PresetManager::load (int index)
{
    if (! juce::isPositiveAndBelow (index, int (presets.size())))
        return false;
    apply (presets[size_t (index)]);
    currentIndex = index;
    return true;
}

bool PresetManager::loadByName (const juce::String& name) { return load (indexOf (name)); }

void PresetManager::step (int delta)
{
    if (presets.empty())
        return;
    const int n = int (presets.size());
    const int from = currentIndex < 0 ? (delta > 0 ? -1 : 0) : currentIndex;
    load (((from + delta) % n + n) % n);
}

juce::String PresetManager::save (const juce::String& rawName, const juce::String& category)
{
    const auto name = juce::File::createLegalFileName (rawName.trim());
    if (name.isEmpty())
        return "Please give the preset a name.";
    for (const auto& p : factory)
        if (sameName (p.name, name))
            return "\"" + name + "\" is a factory preset. Please choose another name.";

    if (! userFolder.createDirectory())
        return "Couldn't create the folder " + userFolder.getFullPathName();

    const auto file = userFolder.getChildFile (name + fileExtension);
    if (! toXml (name, category.isEmpty() ? "User" : category)->writeTo (file))
        return "Couldn't write " + file.getFullPathName();

    currentName = name;
    loadedValues = captureCurrent();
    refresh();
    return {};
}

bool PresetManager::remove (int index)
{
    if (! juce::isPositiveAndBelow (index, int (presets.size())) || presets[size_t (index)].factory)
        return false;
    const auto removedName = presets[size_t (index)].name;
    if (! presets[size_t (index)].file.deleteFile())
        return false;
    if (sameName (removedName, currentName))
        currentName = {};
    refresh();
    return true;
}

juce::String PresetManager::import (const juce::File& file)
{
    auto xml = juce::parseXML (file);
    if (xml == nullptr)
        return "That file isn't a SnackVerb preset.";
    auto p = parse (*xml);
    if (! p)
        return "That file isn't a SnackVerb preset.";
    if (! userFolder.createDirectory())
        return "Couldn't create the folder " + userFolder.getFullPathName();
    const auto dest = userFolder.getChildFile (juce::File::createLegalFileName (p->name) + fileExtension);
    if (! xml->writeTo (dest))
        return "Couldn't write " + dest.getFullPathName();
    refresh();
    loadByName (p->name);
    return {};
}

bool PresetManager::isDirty() const
{
    if (currentName.isEmpty())
        return false;
    const auto now = captureCurrent();
    for (const auto& [id, value] : now)
    {
        if (mixLock && id == params::id::mix)
            continue;
        const auto it = loadedValues.find (id);
        if (it == loadedValues.end())
            return true;
        auto* p = apvts.getParameter (id);
        if (std::abs (p->convertTo0to1 (value) - p->convertTo0to1 (it->second)) > 1.0e-4f)
            return true;
    }
    return false;
}

void PresetManager::restoreCurrent (const juce::String& name)
{
    currentName = name;
    currentIndex = indexOf (name);
    // Compare against the preset itself when we have it, so a session saved
    // with edits still shows as modified.
    if (currentIndex >= 0)
    {
        const auto& p = presets[size_t (currentIndex)];
        loadedValues.clear();
        for (const auto& id : params::allIds())
            if (auto* param = apvts.getParameter (id))
            {
                const auto it = p.values.find (id);
                loadedValues[id] = it != p.values.end() ? it->second : param->convertFrom0to1 (param->getDefaultValue());
            }
    }
    else
    {
        loadedValues = captureCurrent();
    }
}
} // namespace sv
