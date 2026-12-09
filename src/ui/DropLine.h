#pragma once

#include <JuceHeader.h>
#include "Theme.h"
#include "../model/TrackOrder.h"

namespace tonkori::ui
{
    /** Reordering by dragging: a lit line where the dragged track will land. The dragged
        component owns it; it lives in the parent while the drag lasts. */
    class DropLine : public juce::Component
    {
    public:
        DropLine() { setInterceptsMouseClicks (false, false); }
        void paint (juce::Graphics& g) override
        {
            g.setColour (colours::lightEdge);
            g.fillRoundedRectangle (getLocalBounds().toFloat(), 1.5f);
        }
    };

    /** The drag of one item among its siblings of type T, along y (vertical) or x. */
    template <typename T>
    struct ReorderDrag
    {
        bool active = false;
        int slot = -1;
        std::unique_ptr<DropLine> line;

        /** Updates the slot and the line for a drag event on item (a child of its list). */
        void update (T& item, const juce::MouseEvent& e, bool vertical)
        {
            auto* parent = item.getParentComponent();
            if (parent == nullptr) return;
            const auto p = e.getEventRelativeTo (parent).getPosition();
            auto items = siblings (item);
            juce::Array<int> mids;
            for (auto* s : items) mids.add (vertical ? s->getBounds().getCentreY() : s->getBounds().getCentreX());
            slot = trackorder::dropIndex (mids, vertical ? p.y : p.x);
            if (line == nullptr) { line = std::make_unique<DropLine>(); parent->addAndMakeVisible (*line); }
            if (items.isEmpty()) return;
            const auto edge = slot < items.size() ? (vertical ? items[slot]->getY() : items[slot]->getX())
                                                  : (vertical ? items.getLast()->getBottom() : items.getLast()->getRight());
            if (vertical) line->setBounds (0, edge - 2, parent->getWidth(), 4);
            else          line->setBounds (edge - 2, 0, 4, parent->getHeight());
            line->toFront (false);
            active = true;
        }

        /** The index the item moves to (its own slot counted out), or -1. */
        int finish (T& item)
        {
            line = nullptr;
            if (! active) return -1;
            active = false;
            const int current = siblings (item).indexOf (&item);
            if (current < 0 || slot < 0) return -1;
            return slot > current ? slot - 1 : slot;
        }

        static juce::Array<T*> siblings (T& item)
        {
            juce::Array<T*> r;
            if (auto* parent = item.getParentComponent())
                for (auto* c : parent->getChildren())
                    if (auto* s = dynamic_cast<T*> (c); s != nullptr && s->isVisible() && s->getTrack() != nullptr) r.add (s);
            std::sort (r.begin(), r.end(), [] (T* a, T* b) { return a->getY() != b->getY() ? a->getY() < b->getY() : a->getX() < b->getX(); });
            return r;
        }
    };
}
