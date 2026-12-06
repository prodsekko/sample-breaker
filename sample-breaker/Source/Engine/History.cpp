#include "History.h"
#include "Paths.h"

namespace sb
{
static juce::String stemKey (StemId id) { return stemFileTag (id).toLowerCase(); }

static bool stemFromKey (const juce::String& k, StemId& id)
{
    for (auto s : { StemId::instrumental, StemId::vocals, StemId::drums, StemId::bass, StemId::other })
        if (stemKey (s) == k) { id = s; return true; }
    return false;
}

bool HistoryEntry::stemsExist() const
{
    if (stems.empty())
        return false;
    for (auto& s : stems)
        if (! s.second.existsAsFile())
            return false;
    return true;
}

juce::var HistoryEntry::toVar() const
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("id", id);
    o->setProperty ("title", title);
    o->setProperty ("source", source.getFullPathName());
    o->setProperty ("date", date.toISO8601 (true));
    o->setProperty ("bpm", bpm);
    o->setProperty ("keyTonic", key.tonic);
    o->setProperty ("keyMinor", key.minor);
    o->setProperty ("numStems", numStems);
    o->setProperty ("quality", quality == Quality::high ? "high" : "fast");

    juce::Array<juce::var> list;
    for (auto& s : stems)
    {
        auto* so = new juce::DynamicObject();
        so->setProperty ("stem", stemKey (s.first));
        so->setProperty ("file", s.second.getFullPathName());
        list.add (juce::var (so));
    }
    o->setProperty ("stems", list);
    return juce::var (o);
}

bool HistoryEntry::fromVar (const juce::var& v, HistoryEntry& e)
{
    if (! v.isObject())
        return false;
    e.id = v["id"].toString();
    e.title = v["title"].toString();
    e.source = juce::File (v["source"].toString());
    e.date = juce::Time::fromISO8601 (v["date"].toString());
    e.bpm = (double) v["bpm"];
    e.key.tonic = (int) v["keyTonic"];
    e.key.minor = (bool) v["keyMinor"];
    e.numStems = (int) v["numStems"] == 4 ? 4 : 2;
    e.quality = v["quality"].toString() == "high" ? Quality::high : Quality::fast;
    e.stems.clear();
    if (auto* arr = v["stems"].getArray())
        for (auto& s : *arr)
        {
            StemId id;
            if (stemFromKey (s["stem"].toString(), id))
                e.stems.push_back ({ id, juce::File (s["file"].toString()) });
        }
    return e.id.isNotEmpty() && ! e.stems.empty();
}

std::vector<HistoryEntry> History::load()
{
    std::vector<HistoryEntry> entries;
    auto f = Paths::historyFile();
    if (! f.existsAsFile())
        return entries;

    auto json = juce::JSON::parse (f);
    if (auto* arr = json.getArray())
        for (auto& v : *arr)
        {
            HistoryEntry e;
            if (HistoryEntry::fromVar (v, e))
                entries.push_back (std::move (e));
        }
    return entries;
}

void History::save (const std::vector<HistoryEntry>& entries)
{
    juce::Array<juce::var> arr;
    for (size_t i = 0; i < entries.size() && i < 60; ++i)
        arr.add (entries[i].toVar());

    auto f = Paths::historyFile();
    auto tmp = f.getSiblingFile ("history.tmp");
    if (tmp.replaceWithText (juce::JSON::toString (juce::var (arr))))
        tmp.moveFileTo (f);
}

void History::put (const HistoryEntry& entry)
{
    auto entries = load();
    // Same id, or the same song separated the same way (its files were overwritten): keep one.
    entries.erase (std::remove_if (entries.begin(), entries.end(),
                                   [&] (const HistoryEntry& e)
                                   {
                                       return e.id == entry.id
                                           || (e.source == entry.source && e.numStems == entry.numStems);
                                   }),
                   entries.end());
    entries.insert (entries.begin(), entry);
    save (entries);
}
} // namespace sb
