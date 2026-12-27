// Included by MainComponent.cpp. The arrow keys in the arrangement (editing feel, 1): Up and Down step from track to track
// with the cursor's time kept, with Shift the arrows select from the cursor on, and the loop, once clicked, is what the
// arrows move (ViewState::loopChosen). Left and Right by themselves are nudge().

/** The next line of the grid from here, before it or after it. */
te::TimePosition MainComponent::nextGridLine (te::TimePosition from, int direction) const
{
    auto& ts = edit->tempoSequence;
    const double beat = ts.toBeats (from).inBeats(), g = juce::jmax (1.0e-6, view->gridBeats (from).inBeats());
    const double line = direction > 0 ? std::floor (beat / g + 1.0e-6) + 1.0 : std::ceil (beat / g - 1.0e-6) - 1.0;
    const auto t = ts.toTime (te::BeatPosition::fromBeats (line * g));
    return t < 0_tp ? 0_tp : t;
}

/** Up and Down: the track above or below, the cursor's time kept; selected time goes there with it. With Shift, that track
    too, from the one where it began. */
void MainComponent::stepTrack (int by, bool extend)
{
    if (edit == nullptr || view == nullptr) return;
    if (! extend && view->loopChosen()) { moveLoop (0, -by); return; }          // the loop, by its own length: up is later
    const auto shown = tonkori::groups::visibleTracks (*edit);
    if (shown.isEmpty()) return;
    auto place = [&] (te::EditItemID id) { for (int i = 0; i < shown.size(); ++i) if (shown[i]->itemID == id) return i; return -1; };
    int first = -1, last = -1;
    auto count = [&] (te::EditItemID id) { if (const int i = place (id); i >= 0) { first = first < 0 ? i : juce::jmin (first, i); last = juce::jmax (last, i); } };
    if (view->timeSelection) for (auto& id : view->rangeTracks) count (id);
    else for (auto* t : getSelectedTracks()) count (t->itemID);
    const bool none = first < 0;
    if (none) first = last = place (getTargetTrack() != nullptr ? getTargetTrack()->itemID : shown.getFirst()->itemID);
    if (first < 0) first = last = 0;

    const int end = shown.size() - 1;
    int show = 0;
    if (extend)
    {
        // the edge away from the track it began on is the one that moves
        const int from = place (stepFrom);
        const bool downwards = from != last || first == last;
        if (first == last) stepFrom = shown[first]->itemID;
        const int anchor = downwards ? first : last;
        show = juce::jlimit (0, end, (downwards ? last : first) + by);
        first = juce::jmin (anchor, show); last = juce::jmax (anchor, show);
    }
    else
    {
        show = first = last = none ? first : juce::jlimit (0, end, by < 0 ? first - 1 : last + 1);
        stepFrom = shown[first]->itemID;
    }

    selectionManager.deselectAll();
    if (view->timeSelection)
    {
        view->rangeTracks.clear();
        for (int i = first; i <= last; ++i) view->rangeTracks.add (shown[i]->itemID);
    }
    else
        for (int i = first; i <= last; ++i) selectionManager.addToSelection (shown[i]);
    view->trackFocus = false;
    if (arrange) arrange->showTrack (*shown[show]);
    view->changed();
}

/** Shift with Left and Right: time selected from the cursor on, a line of the grid at a time, and let go of the same way. */
void MainComponent::extendTime (int direction)
{
    if (edit == nullptr || view == nullptr) return;
    const auto was = view->timeSelection;
    auto near = [] (te::TimePosition a, te::TimePosition b) { return std::abs ((a - b).inSeconds()) < 1.0e-6; };
    if (! was || ! (near (extendFrom, was->getStart()) || near (extendFrom, was->getEnd()))) extendFrom = was ? was->getStart() : insertMarker();
    const auto edge = ! was ? extendFrom : near (extendFrom, was->getStart()) ? was->getEnd() : was->getStart();
    const auto to = nextGridLine (edge, direction);
    const bool past = was && (to < extendFrom) != (edge < extendFrom);        // back where it began (or, off the grid, past it)
    if (! was)
    {
        view->rangeTracks.clear();
        const auto shown = tonkori::groups::visibleTracks (*edit);
        for (auto* t : getSelectedTracks()) if (auto* at = dynamic_cast<te::AudioTrack*> (t); at != nullptr && shown.contains (at)) view->rangeTracks.addIfNotAlreadyThere (at->itemID);
        if (view->rangeTracks.isEmpty()) if (auto* t = getTargetTrack()) view->rangeTracks.add (t->itemID);
        selectionManager.deselectAll();
    }
    if (near (to, extendFrom) || past)
    {
        // nothing selected any more: the cursor where it was, on the track it was on
        view->timeSelection.reset();
        juce::Array<te::Track*> on;
        for (auto& id : view->rangeTracks) if (auto* t = te::findTrackForID (*edit, id)) on.add (t);
        view->rangeTracks.clear();
        selectionManager.deselectAll();
        for (auto* t : on) selectionManager.addToSelection (t);
        view->cursorTo (extendFrom);
    }
    else
    {
        view->timeSelection = te::TimeRange (juce::jmin (to, extendFrom), juce::jmax (to, extendFrom));
        view->cursorTo (view->timeSelection->getStart());
    }
    if (arrange) arrange->showTime (to);
    view->changed();
}

/** The loop put somewhere else; if it is what is selected, the selection and the cursor go with it. */
void MainComponent::putLoop (te::TimeRange r)
{
    auto& t = edit->getTransport();
    if (t.isRecording()) { statusBar.flashMessage ("Recording: the loop stays as it is until Stop"); return; }
    const bool with = view != nullptr && view->loopChosen();
    t.setLoopRange (r);
    if (with) { view->timeSelection = r; view->cursorTo (r.getStart()); }
    if (arrange) arrange->showTime (r.getStart());
    if (view) view->changed();
}

/** The loop moved by so many steps of the nudge, or of its own length (in beats, so it keeps its bars where the tempo changes). */
void MainComponent::moveLoop (int steps, int lengths)
{
    if (edit == nullptr) return;
    auto& ts = edit->tempoSequence;
    const auto r = edit->getTransport().getLoopRange();
    if (r.getLength() <= 0_td) return;
    const auto from = ts.toBeats (r.getStart()), to = ts.toBeats (r.getEnd());
    const auto length = to - from;
    auto start = from + te::BeatDuration::fromBeats (length.inBeats() * lengths);
    if (steps != 0) { const auto step = nudgeStep (r.getStart()); start = ts.toBeats (steps > 0 ? r.getStart() + step : r.getStart() - step); }
    if (start.inBeats() < -1.0e-9) { if (lengths != 0) return; start = {}; }
    putLoop ({ ts.toTime (start), ts.toTime (start + length) });
}

/** Its end moved a line of the grid (0: doubled or halved instead); it never gets shorter than one step of the grid. */
void MainComponent::sizeLoop (int lines, double times)
{
    if (edit == nullptr || view == nullptr) return;
    auto& ts = edit->tempoSequence;
    const auto r = edit->getTransport().getLoopRange();
    if (r.getLength() <= 0_td) { statusBar.flashMessage ("There is no loop yet: drag in the strip above the ruler, or Loop Selection"); return; }
    const auto start = ts.toBeats (r.getStart());
    const double length = (ts.toBeats (r.getEnd()) - start).inBeats(), least = view->gridBeats (r.getStart()).inBeats();
    const double to = lines != 0 ? (ts.toBeats (nextGridLine (r.getEnd(), lines)) - start).inBeats() : length * times;
    if (to < length && to < least - 1.0e-6) return;
    putLoop ({ r.getStart(), ts.toTime (start + te::BeatDuration::fromBeats (to)) });
}

bool MainComponent::performArrowCommand (juce::CommandID id)
{
    switch (id)
    {
        case Cmd::trackAbove:  stepTrack (-1, false); return true;
        case Cmd::trackBelow:  stepTrack (1, false); return true;
        case Cmd::extendUp:    stepTrack (-1, true); return true;
        case Cmd::extendDown:  stepTrack (1, true); return true;
        case Cmd::extendLeft:  extendTime (-1); return true;
        case Cmd::extendRight: extendTime (1); return true;
        case Cmd::loopLonger:  sizeLoop (1, 1.0); return true;
        case Cmd::loopShorter: sizeLoop (-1, 1.0); return true;
        case Cmd::loopDouble:  sizeLoop (0, 2.0); return true;
        case Cmd::loopHalve:   sizeLoop (0, 0.5); return true;
        default: return false;
    }
}
