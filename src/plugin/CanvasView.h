// The "Canvas" tab (package 8, stages a to c): the patch as nodes and cables. It reads the same graph as everything else (sqn::buildGraph from the
// Session's document, nothing of its own); every change goes through the command layer (connectCommand, disconnectCommand, SetNodePos) and so has undo.
//   a) nodes for the slots, morph nodes, the XY pad, the macros and the output; cables for what the patch reads; double-click opens a slot's formula
//   b) drag from an output to an input: only matching inputs light up, the others are greyed out with the reason; Delete removes the selected cable
//   c) drag nodes (one undo step, the place is saved in the patch), zoom (Cmd/Ctrl + wheel, pinch), pan (two fingers, Space + drag, drag on the empty canvas)
// Signal types differ by line style and port shape as well as by colour: audio solid + circle, pitch dashed + diamond, control dotted + square.
// No timer runs while the canvas is hidden.
#pragma once
#include <map>
#include "PluginProcessor.h"
#include "SlotPanel.h"
#include "ThemeDraw.h"
#include "Ui.h"
#include "sqn/curves.h"
#include "sqn/graph.h"

namespace ui
{
class EffectsPanel;
class ParamControl;
struct MacroLearn;

class CanvasView : public juce::Component, public juce::TooltipClient, private juce::Timer
{
public:
    // `curves`: the preview curves of the slot list, the same data the nodes show in small.
    CanvasView (SqnProcessor&, sqn::curves::CurveSource& curves, std::function<void (const sqn::CommandResult&)> reportError, MacroLearn&);
    ~CanvasView() override;

    std::function<void (sqn::SlotId)> onOpenSlot;  // double-click on a slot node
    std::function<void()> flushEdits;             // apply what is still being typed, before an edit that rewrites formulas

    // ---- the context menu (right click, or Shift+F10 for the selection): only things that exist elsewhere too.
    juce::PopupMenu buildMenu (juce::Point<float> screen);  // for what is at this point
    juce::PopupMenu buildSelectionMenu();                   // for what is selected, else for the empty canvas
    void performMenu (int itemId);
    // How a menu gets on the screen; tests replace it, so that no window opens.
    std::function<void (CanvasView&, juce::PopupMenu, juce::Rectangle<int>)> showMenu;
    enum MenuId { kOpen = 1, kSwitch, kDeleteSlot, kDeleteMorph, kZoom, kArrange, kShowAll, kAddSlot, kCut = 100 };  // kCut + n: the n-th cable offered

    // ---- the small curve in a slot node
    static constexpr float kMiniMinZoom = 0.6f;  // smaller than this it is only noise and is left out
    juce::Rectangle<float> miniRect (uint32_t slot) const;        // canvas units; empty if the node has none
    const sqn::curves::Curve* miniCurve (uint32_t slot);          // computed if needed; null if the node has none
    int miniComputeCount() const { return miniComputes; }
    bool showMiniCurves = true;                                   // tests and the repaint measurement switch them off

    // The cable a dragged slot node lies on, and what dropping it there would do (tests).
    bool spliceTarget (sqn::GraphEdge& edge, sqn::SpliceIssue& issue) const;

    void refresh();  // the document changed (or the theme/language did)
    void retext();
    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override { applyTheme(); repaint(); }
    void visibilityChanged() override { leaveIfHidden(); updateTimer(); }
    void parentHierarchyChanged() override { leaveIfHidden(); updateTimer(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
            openMenu (buildMenu (e.position), e.position);
        else
            press (e.position, spaceDown());
    }
    // Is the space bar physically down (Space + drag pans): the real state of the machine; tests replace it.
    std::function<bool()> spaceDown = [] { return juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::spaceKey); };
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (drag != Drag::Node || e.mouseWasDraggedSinceMouseDown())  // a click with a slightly moving hand does not move the node
            dragTo (e.position);
    }
    void mouseUp (const juce::MouseEvent& e) override { release (e.position); }
    void mouseMove (const juce::MouseEvent& e) override { hover (e.position); }
    void mouseExit (const juce::MouseEvent&) override { hoverTip = {}; }
    void mouseDoubleClick (const juce::MouseEvent& e) override { doubleClick (e.position); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify (const juce::MouseEvent& e, float scaleFactor) override { zoomAt (e.position, scaleFactor); }
    bool keyPressed (const juce::KeyPress&) override;
    juce::String getTooltip() override { return hoverTip; }

    // ---- the view: canvas units -> screen: screen = area.topLeft + (canvas - origin) * zoom. Not part of the patch.
    float zoom() const { return zoom_; }
    juce::Point<float> viewOrigin() const { return origin; }
    juce::Rectangle<int> canvasArea() const;
    void fitAll();
    void fitSelection();
    void zoomAt (juce::Point<float> screen, float factor);  // pinch and Cmd/Ctrl + wheel; the point under the cursor stays
    void panBy (float dxScreen, float dyScreen);            // two-finger scroll: the content follows the fingers
    juce::Point<float> toScreen (juce::Point<float> canvas) const;
    juce::Point<float> toCanvas (juce::Point<float> screen) const;
    static constexpr float kMinZoom = 0.35f, kMaxZoom = 2.5f;

    // ---- what the mouse handlers do, as calls (the tests use these instead of synthesising events). Positions are in this component's coordinates.
    void press (juce::Point<float> screen, bool spaceHeld);
    void dragTo (juce::Point<float> screen);
    void release (juce::Point<float> screen);
    void hover (juce::Point<float> screen);
    void doubleClick (juce::Point<float> screen);
    bool deleteSelection();
    // A click on a macro node opens its knob beside the node, a click on an effect node all controls of the effect: the same as in the
    // Sound and Effects tabs. A click elsewhere or Esc closes them.
    void openKnob (int macro) { openControls (sqn::CanvasKind::Macro, static_cast<uint32_t> (macro + 1)); }
    void openControls (sqn::CanvasKind, uint32_t id);
    void closeKnob();
    ParamControl* openedKnob() const;    // null = closed, or an effect's
    EffectsPanel* openedEffect() const;  // null = closed, or a macro's

    // ---- inspection (tests, and the editor)
    std::vector<juce::Point<float>> cableLine (const sqn::GraphEdge& e) const { return geomOf (e).line; }  // canvas units
    const sqn::Graph& graph() const { return graph_; }
    juce::Rectangle<float> nodeRect (sqn::CanvasKind, uint32_t id) const;  // canvas units, with a drag in progress applied
    juce::Point<float> portScreenPos (const sqn::PortRef&) const;
    juce::String hint() const { return hintText; }
    bool isDraggingCable() const { return drag == Drag::Cable; }
    bool isDraggingNode() const { return drag == Drag::Node; }
    bool portLit (const sqn::PortRef&) const;     // while a cable is dragged: a valid target
    bool portGreyed (const sqn::PortRef&) const;  // while a cable is dragged: refused
    bool hasSelection() const { return sel != Sel::None; }
    bool selectedNode (sqn::CanvasKind&, uint32_t&) const;
    bool selectedEdge (sqn::GraphEdge&) const;
    void selectNode (sqn::CanvasKind, uint32_t id);
    void selectEdge (const sqn::GraphEdge&);
    void clearSelection();
    juce::Button& fitAllButton() { return fitAllBtn; }
    juce::Button& fitSelectionButton() { return fitSelBtn; }
    juce::Button& arrangeButton() { return arrangeBtn; }
    // Lays the nodes out tidily for the visible area: one undo step, nothing but positions. Only ever on the person's click.
    void arrange();
    bool animating() const { return isTimerRunning(); }  // the timer watches for notes; the dots move only on the cables that flow
    bool edgeFlows (const sqn::GraphEdge&) const;
    float dotPhase() const { return phase; }
    void tickDots();  // one step of the timer: read the voices, move the dots. Public for the tests.
    std::function<double()> clockMs = [] { return juce::Time::getMillisecondCounterHiRes(); };  // tests replace it
    static constexpr double kFlowHoldMs = 150.0;  // so that the zero crossings of an oscillator do not flicker
    static juce::String issueText (sqn::ConnectIssue);
    static juce::String effectName (uint32_t effectNode);
    static juce::String effectSettingName (int setting);

private:
    enum class Drag { None, Cable, Node, Pan };
    enum class Sel { None, Node, Edge };
    struct NodeView
    {
        sqn::GraphNode node;
        juce::Rectangle<float> rect;
    };
    struct Hit
    {
        enum Kind { None, Port, Node, Edge } kind = None;
        sqn::PortRef port;
        sqn::CanvasKind nodeKind = sqn::CanvasKind::Slot;
        uint32_t nodeId = 0;
        int edge = -1;
    };
    struct Geom  // a cable as a line (sqn::Cable), in canvas units
    {
        std::vector<juce::Point<float>> line;
        juce::Point<float> start() const { return line.empty() ? juce::Point<float>() : line.front(); }
        juce::Point<float> end() const { return line.empty() ? juce::Point<float>() : line.back(); }
        juce::Path path() const;
        juce::Point<float> at (float t) const;
    };

    struct KnobPopup;
    void leaveIfHidden() { if (! isVisible() || getParentComponent() == nullptr) closeKnob(); }
    void placeKnob();  // beside its node, wherever the view shows that now

    void applyTheme();
    void updateTimer();
    void timerCallback() override { tickDots(); }
    bool updateFlow (double nowMs);  // recomputes `flow` from the held values; true if it changed
    void restDots();
    NodeView* viewOf (sqn::CanvasKind, uint32_t id);
    const NodeView* viewOf (sqn::CanvasKind, uint32_t id) const;
    juce::Point<float> portPos (const NodeView&, const sqn::PortRef&) const;
    Geom geomOf (const sqn::GraphEdge&) const;
    void routeAll();
    void dropStaleDrag();
    Hit hitAt (juce::Point<float> screen) const;
    bool portConnected (const sqn::PortRef&) const;
    sqn::DisconnectIssue cutEdge (const sqn::GraphEdge&);
    void connect (const sqn::PortRef& from, const sqn::PortRef& to);
    void setHint (const juce::String& t) { if (t != hintText) { hintText = t; repaint(); } }
    juce::String nodeName (sqn::CanvasKind, uint32_t id) const;
    juce::String portName (const sqn::PortRef&) const;
    static juce::String signalName (sqn::SignalType);
    juce::Colour signalColour (sqn::SignalType) const;
    juce::String hintFor() const;
    void paintNode (juce::Graphics&, const NodeView&, bool selected);
    void paintMini (juce::Graphics&, const NodeView&);
    void refreshMiniCurves();
    void findSplice();
    juce::String spliceText (const sqn::GraphEdge&, const sqn::SplicePlan&) const;
    void deleteSlot (uint32_t id);
    juce::String deleteRefusal (const sqn::DeletePlan& p) const;
    juce::String deleteText (const juce::String& deleted, const juce::String& role, bool moved, const sqn::DeletePlan& p) const;
    void openMenu (juce::PopupMenu, juce::Point<float> screen);
    juce::PopupMenu menuFor (const Hit&, juce::Point<float> screen);
    std::vector<sqn::Target> menuTargets;  // "Go to" of the open menu (a macro node)
    void paintPort (juce::Graphics&, juce::Point<float> c, sqn::SignalType, bool filled, int state /* 0 normal, 1 lit, 2 greyed */) const;
    void paintEdge (juce::Graphics&, const sqn::GraphEdge&, bool selected, bool moving) const;
    void paintWireEnd (juce::Graphics&, juce::Point<float> p, juce::Colour) const;
    void paintLegend (juce::Graphics&, juce::Rectangle<int> area) const;
    void paintGrid (juce::Graphics&, juce::Rectangle<int> area) const;
    void rebuildViews();
    juce::Rectangle<float> contentBounds() const;
    void zoomToRect (juce::Rectangle<float> canvasRect, float maxZoom);

    SqnProcessor& proc;
    MacroLearn& learn;
    std::unique_ptr<KnobPopup> knob;
    std::function<void (const sqn::CommandResult&)> reportError;
    juce::TextButton fitAllBtn, fitSelBtn, arrangeBtn;
    sqn::Graph graph_;
    std::vector<NodeView> views;
    std::vector<sqn::Cable> cables;  // one per edge of graph_
    std::vector<float> routedBoxes;       // what `cables` was routed for
    std::vector<sqn::GraphEdge> routedEdges;
    float zoom_ = 1.0f;
    juce::Point<float> origin;  // canvas point at the top left of the canvas area
    bool needsFit = true;
    float phase = 0.0f;  // moving signal dots; 0 = their resting places
    std::vector<bool> flow;  // one flag per edge of graph_
    // Until when each value of the live voices counts (clockMs); 0 = not.
    double soundingUntil = 0.0, levelUntil = 0.0;
    std::array<double, sqn::kNumSlots> slotUntil {};
    uint32_t liveSerial = 0;

    Sel sel = Sel::None;
    sqn::CanvasKind selKind = sqn::CanvasKind::Slot;
    uint32_t selId = 0;
    sqn::GraphEdge selEdge;

    Drag drag = Drag::None;
    uint64_t dragPatch = 0;  // the sound a cable or node drag started in
    sqn::PortRef cableFrom;
    juce::Point<float> cableEnd;  // screen
    std::vector<sqn::PortCheck> checks;
    bool hasSplice = false;  // the dragged node lies on `spliceEdge`
    sqn::GraphEdge spliceEdge;
    sqn::SplicePlan splice;

    sqn::curves::CurveSource& curveSource;
    std::map<uint32_t, sqn::curves::Curve> minis;  // by slot id, valid for `miniKey`
    std::vector<float> miniKey;
    int miniComputes = 0;

    // What the open menu was built for.
    std::vector<sqn::GraphEdge> menuCuts;
    Hit menuHit;
    uint64_t menuPatch = 0;  // the sound the open menu speaks about
    juce::Point<float> menuPoint;  // canvas units

    sqn::CanvasKind dragKind = sqn::CanvasKind::Slot;
    uint32_t dragId = 0;
    juce::Point<float> dragGrab;  // canvas offset of the mouse inside the node
    bool dragMoved = false;
    juce::Point<float> panLast;

    juce::String hintText, hoverTip;
    GlowCache selectionGlow;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CanvasView)
};
}
