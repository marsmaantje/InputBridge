#include <gtest/gtest.h>
#include "Core/UndoRedo.h"
#include "Core/EditGesture.h"

#include <string>
#include <vector>

// ─── Helpers ──────────────────────────────────────────────────────────────────

/// Builds a LambdaCommand that appends to two vectors so tests can verify
/// the exact execution and undo sequence.
static std::unique_ptr<ICommand> MakeCmd(
    const std::string&    desc,
    std::vector<std::string>& execLog,
    std::vector<std::string>& undoLog)
{
    return std::make_unique<LambdaCommand>(
        desc,
        [desc, &execLog]() { execLog.push_back(desc + ":exec"); },
        [desc, &undoLog]() { undoLog.push_back(desc + ":undo"); }
    );
}

// ═════════════════════════════════════════════════════════════════════════════
// Initial state
// ═════════════════════════════════════════════════════════════════════════════

TEST(UndoRedoManager, InitiallyNothingToUndoOrRedo) {
    UndoRedoManager mgr;
    EXPECT_FALSE(mgr.CanUndo());
    EXPECT_FALSE(mgr.CanRedo());
    EXPECT_EQ(mgr.GetUndoCount(), 0u);
    EXPECT_EQ(mgr.GetRedoCount(), 0u);
}

TEST(UndoRedoManager, DescriptionsEmptyWhenStacksEmpty) {
    UndoRedoManager mgr;
    EXPECT_TRUE(mgr.GetUndoDescription().empty());
    EXPECT_TRUE(mgr.GetRedoDescription().empty());
}

// ═════════════════════════════════════════════════════════════════════════════
// ExecuteCommand
// ═════════════════════════════════════════════════════════════════════════════

TEST(UndoRedoManager, ExecuteRunsTheCommand) {
    std::vector<std::string> exec, undo;
    UndoRedoManager mgr;
    mgr.ExecuteCommand(MakeCmd("A", exec, undo));
    ASSERT_EQ(exec.size(), 1u);
    EXPECT_EQ(exec[0], "A:exec");
}

TEST(UndoRedoManager, ExecuteAddsToUndoStack) {
    std::vector<std::string> exec, undo;
    UndoRedoManager mgr;
    mgr.ExecuteCommand(MakeCmd("A", exec, undo));
    EXPECT_TRUE(mgr.CanUndo());
    EXPECT_EQ(mgr.GetUndoCount(), 1u);
}

TEST(UndoRedoManager, ExecuteDoesNotPopulateRedoStack) {
    std::vector<std::string> exec, undo;
    UndoRedoManager mgr;
    mgr.ExecuteCommand(MakeCmd("A", exec, undo));
    EXPECT_FALSE(mgr.CanRedo());
}

TEST(UndoRedoManager, ExecuteNullCommandIsIgnored) {
    UndoRedoManager mgr;
    mgr.ExecuteCommand(nullptr);   // must not crash
    EXPECT_FALSE(mgr.CanUndo());
}

TEST(UndoRedoManager, ExecuteClearsRedoStack) {
    std::vector<std::string> exec, undo;
    UndoRedoManager mgr;
    mgr.ExecuteCommand(MakeCmd("A", exec, undo));
    mgr.Undo();
    EXPECT_TRUE(mgr.CanRedo());

    // A new execute should wipe the redo stack
    mgr.ExecuteCommand(MakeCmd("B", exec, undo));
    EXPECT_FALSE(mgr.CanRedo());
}

// ═════════════════════════════════════════════════════════════════════════════
// Undo
// ═════════════════════════════════════════════════════════════════════════════

TEST(UndoRedoManager, UndoCallsUndoFunction) {
    std::vector<std::string> exec, undo;
    UndoRedoManager mgr;
    mgr.ExecuteCommand(MakeCmd("A", exec, undo));
    mgr.Undo();
    ASSERT_EQ(undo.size(), 1u);
    EXPECT_EQ(undo[0], "A:undo");
}

TEST(UndoRedoManager, UndoReturnsTrueWhenAvailable) {
    std::vector<std::string> exec, undo;
    UndoRedoManager mgr;
    mgr.ExecuteCommand(MakeCmd("A", exec, undo));
    EXPECT_TRUE(mgr.Undo());
}

TEST(UndoRedoManager, UndoReturnsFalseWhenEmpty) {
    UndoRedoManager mgr;
    EXPECT_FALSE(mgr.Undo());
}

TEST(UndoRedoManager, UndoMovesCommandToRedoStack) {
    std::vector<std::string> exec, undo;
    UndoRedoManager mgr;
    mgr.ExecuteCommand(MakeCmd("A", exec, undo));
    mgr.Undo();
    EXPECT_FALSE(mgr.CanUndo());
    EXPECT_TRUE(mgr.CanRedo());
    EXPECT_EQ(mgr.GetRedoCount(), 1u);
}

// ═════════════════════════════════════════════════════════════════════════════
// Redo
// ═════════════════════════════════════════════════════════════════════════════

TEST(UndoRedoManager, RedoReExecutesCommand) {
    std::vector<std::string> exec, undo;
    UndoRedoManager mgr;
    mgr.ExecuteCommand(MakeCmd("A", exec, undo));
    mgr.Undo();
    exec.clear();
    mgr.Redo();
    ASSERT_EQ(exec.size(), 1u);
    EXPECT_EQ(exec[0], "A:exec");
}

TEST(UndoRedoManager, RedoReturnsTrueWhenAvailable) {
    std::vector<std::string> exec, undo;
    UndoRedoManager mgr;
    mgr.ExecuteCommand(MakeCmd("A", exec, undo));
    mgr.Undo();
    EXPECT_TRUE(mgr.Redo());
}

TEST(UndoRedoManager, RedoReturnsFalseWhenEmpty) {
    UndoRedoManager mgr;
    EXPECT_FALSE(mgr.Redo());
}

TEST(UndoRedoManager, RedoMovesCommandBackToUndoStack) {
    std::vector<std::string> exec, undo;
    UndoRedoManager mgr;
    mgr.ExecuteCommand(MakeCmd("A", exec, undo));
    mgr.Undo();
    mgr.Redo();
    EXPECT_TRUE(mgr.CanUndo());
    EXPECT_FALSE(mgr.CanRedo());
}

// ═════════════════════════════════════════════════════════════════════════════
// Descriptions
// ═════════════════════════════════════════════════════════════════════════════

TEST(UndoRedoManager, GetUndoDescriptionReturnsTopCommandDescription) {
    std::vector<std::string> exec, undo;
    UndoRedoManager mgr;
    mgr.ExecuteCommand(MakeCmd("First",  exec, undo));
    mgr.ExecuteCommand(MakeCmd("Second", exec, undo));
    EXPECT_EQ(mgr.GetUndoDescription(), "Second");
}

TEST(UndoRedoManager, GetRedoDescriptionReturnsTopRedoDescription) {
    std::vector<std::string> exec, undo;
    UndoRedoManager mgr;
    mgr.ExecuteCommand(MakeCmd("A", exec, undo));
    mgr.ExecuteCommand(MakeCmd("B", exec, undo));
    mgr.Undo();
    EXPECT_EQ(mgr.GetRedoDescription(), "B");
}

// ═════════════════════════════════════════════════════════════════════════════
// History limit
// ═════════════════════════════════════════════════════════════════════════════

TEST(UndoRedoManager, HistoryLimitTrimOldestCommands) {
    std::vector<std::string> exec, undo;
    UndoRedoManager mgr(3);

    mgr.ExecuteCommand(MakeCmd("1", exec, undo));
    mgr.ExecuteCommand(MakeCmd("2", exec, undo));
    mgr.ExecuteCommand(MakeCmd("3", exec, undo));
    mgr.ExecuteCommand(MakeCmd("4", exec, undo));  // pushes out "1"

    EXPECT_EQ(mgr.GetUndoCount(), 3u);
    // The top of the stack should be the most recent command
    EXPECT_EQ(mgr.GetUndoDescription(), "4");
}

TEST(UndoRedoManager, CustomHistorySizeRespected) {
    std::vector<std::string> exec, undo;
    UndoRedoManager mgr(1);

    mgr.ExecuteCommand(MakeCmd("A", exec, undo));
    mgr.ExecuteCommand(MakeCmd("B", exec, undo));  // trims "A"

    EXPECT_EQ(mgr.GetUndoCount(), 1u);
    EXPECT_EQ(mgr.GetUndoDescription(), "B");
}

// ═════════════════════════════════════════════════════════════════════════════
// Clear
// ═════════════════════════════════════════════════════════════════════════════

TEST(UndoRedoManager, ClearEmptiesBothStacks) {
    std::vector<std::string> exec, undo;
    UndoRedoManager mgr;
    mgr.ExecuteCommand(MakeCmd("A", exec, undo));
    mgr.ExecuteCommand(MakeCmd("B", exec, undo));
    mgr.Undo();
    // undo stack: 1, redo stack: 1
    mgr.Clear();
    EXPECT_FALSE(mgr.CanUndo());
    EXPECT_FALSE(mgr.CanRedo());
    EXPECT_EQ(mgr.GetUndoCount(), 0u);
    EXPECT_EQ(mgr.GetRedoCount(), 0u);
}

// ═════════════════════════════════════════════════════════════════════════════
// Complex sequence
// ═════════════════════════════════════════════════════════════════════════════

TEST(UndoRedoManager, ComplexUndoRedoSequence) {
    std::vector<std::string> exec, undo;
    UndoRedoManager mgr;

    mgr.ExecuteCommand(MakeCmd("A", exec, undo));
    mgr.ExecuteCommand(MakeCmd("B", exec, undo));
    mgr.ExecuteCommand(MakeCmd("C", exec, undo));

    // Undo C, B
    mgr.Undo();  // undo C
    mgr.Undo();  // undo B
    EXPECT_EQ(mgr.GetUndoCount(), 1u);
    EXPECT_EQ(mgr.GetRedoCount(), 2u);

    // Redo B
    mgr.Redo();
    EXPECT_EQ(mgr.GetUndoDescription(), "B");
    EXPECT_EQ(mgr.GetRedoCount(), 1u);

    // New command D wipes the redo stack (C is lost)
    mgr.ExecuteCommand(MakeCmd("D", exec, undo));
    EXPECT_FALSE(mgr.CanRedo());
    EXPECT_EQ(mgr.GetUndoDescription(), "D");
    EXPECT_EQ(mgr.GetUndoCount(), 3u);  // A, B, D
}

// ═════════════════════════════════════════════════════════════════════════════
// LambdaCommand
// ═════════════════════════════════════════════════════════════════════════════

TEST(LambdaCommand, GetDescriptionReturnsSuppliedString) {
    auto cmd = std::make_unique<LambdaCommand>(
        "rename field",
        []() {},
        []() {}
    );
    EXPECT_EQ(cmd->GetDescription(), "rename field");
}

TEST(LambdaCommand, NullFunctorsDoNotCrash) {
    // Passing null std::function objects - Execute/Undo must guard against them.
    LambdaCommand cmd("safe", nullptr, nullptr);
    EXPECT_NO_THROW(cmd.Execute());
    EXPECT_NO_THROW(cmd.Undo());
}

// ═════════════════════════════════════════════════════════════════════════════
// Per-document history
// ═════════════════════════════════════════════════════════════════════════════

TEST(UndoRedoDocuments, UndoCannotTouchAnotherDocument) {
    UndoRedoManager mgr;
    int a = 0, b = 0;
    mgr.SetActiveDocument("protocol-a");
    mgr.ExecuteCommand(std::make_unique<LambdaCommand>("set a", [&] { a = 1; }, [&] { a = 0; }));
    mgr.SetActiveDocument("protocol-b");
    mgr.ExecuteCommand(std::make_unique<LambdaCommand>("set b", [&] { b = 1; }, [&] { b = 0; }));

    EXPECT_TRUE(mgr.Undo());
    EXPECT_EQ(b, 0);
    EXPECT_EQ(a, 1);          // document A is untouched
    EXPECT_FALSE(mgr.Undo()); // nothing more for B, and A is not reachable
    EXPECT_EQ(a, 1);
}

TEST(UndoRedoDocuments, HistoryComesBackWhenTheDocumentIsSelectedAgain) {
    UndoRedoManager mgr;
    int a = 0;
    mgr.SetActiveDocument("a");
    mgr.ExecuteCommand(std::make_unique<LambdaCommand>("set a", [&] { a = 1; }, [&] { a = 0; }));
    mgr.SetActiveDocument("b");
    EXPECT_FALSE(mgr.CanUndo());
    EXPECT_EQ(mgr.GetUndoDescription(), "");
    mgr.SetActiveDocument("a");
    ASSERT_TRUE(mgr.CanUndo());
    EXPECT_EQ(mgr.GetUndoDescription(), "set a");
    EXPECT_TRUE(mgr.Undo());
    EXPECT_EQ(a, 0);
}

TEST(UndoRedoDocuments, ClearDocumentDropsAReplacedOrDeletedDocument) {
    UndoRedoManager mgr;
    int a = 0;
    mgr.SetActiveDocument("a");
    mgr.ExecuteCommand(std::make_unique<LambdaCommand>("set a", [&] { a = 1; }, [&] { a = 0; }));
    mgr.SetActiveDocument("b");
    mgr.ClearDocument("a"); // a is not the active one
    mgr.SetActiveDocument("a");
    EXPECT_FALSE(mgr.CanUndo());
    EXPECT_FALSE(mgr.Undo());
    EXPECT_EQ(a, 1);
}

TEST(UndoRedoDocuments, ClearDocumentOfTheActiveOneLeavesTheOthers) {
    UndoRedoManager mgr;
    int v = 0;
    mgr.SetActiveDocument("a");
    mgr.ExecuteCommand(std::make_unique<LambdaCommand>("a1", [&] { v = 1; }, [&] { v = 0; }));
    mgr.SetActiveDocument("b");
    mgr.ExecuteCommand(std::make_unique<LambdaCommand>("b1", [&] { v = 2; }, [&] { v = 1; }));
    mgr.ClearDocument("b");
    EXPECT_FALSE(mgr.CanUndo());
    mgr.SetActiveDocument("a");
    EXPECT_EQ(mgr.GetUndoCount(), 1u);
}

TEST(UndoRedoDocuments, ClearOnlyClearsTheActiveDocument) {
    UndoRedoManager mgr;
    mgr.SetActiveDocument("a");
    mgr.ExecuteCommand(std::make_unique<LambdaCommand>("a1", [] {}, [] {}));
    mgr.SetActiveDocument("b");
    mgr.ExecuteCommand(std::make_unique<LambdaCommand>("b1", [] {}, [] {}));
    mgr.Clear();
    EXPECT_EQ(mgr.GetUndoCount(), 0u);
    mgr.SetActiveDocument("a");
    EXPECT_EQ(mgr.GetUndoCount(), 1u);
}

TEST(UndoRedoDocuments, RedoBranchAndLimitAreKeptPerDocument) {
    UndoRedoManager mgr(2);
    mgr.SetActiveDocument("a");
    for (int i = 0; i < 4; ++i) mgr.ExecuteCommand(std::make_unique<LambdaCommand>("a", [] {}, [] {}));
    EXPECT_EQ(mgr.GetUndoCount(), 2u);
    EXPECT_TRUE(mgr.Undo());
    EXPECT_TRUE(mgr.CanRedo());
    mgr.SetActiveDocument("b");
    EXPECT_FALSE(mgr.CanRedo());
    mgr.ExecuteCommand(std::make_unique<LambdaCommand>("b", [] {}, [] {}));
    mgr.SetActiveDocument("a");
    EXPECT_TRUE(mgr.CanRedo()); // a new edit in b did not clear a's redo branch
}

TEST(UndoRedoDocuments, DefaultDocumentIsTheEmptyId) {
    UndoRedoManager mgr;
    EXPECT_EQ(mgr.GetActiveDocument(), "");
    mgr.ExecuteCommand(std::make_unique<LambdaCommand>("x", [] {}, [] {}));
    mgr.SetActiveDocument("other");
    mgr.SetActiveDocument("");
    EXPECT_EQ(mgr.GetUndoCount(), 1u);
}

// ═════════════════════════════════════════════════════════════════════════════
// EditGesture: one entry per drag
// ═════════════════════════════════════════════════════════════════════════════

TEST(EditGesture, ADragOfManyFramesIsOneEntry) {
    UndoRedoManager mgr;
    EditGesture<float> g;
    float weight = 0.25f;
    auto apply = [&](const float& v) { weight = v; };

    g.Begin(weight);
    for (int frame = 1; frame <= 60; ++frame) weight = 0.25f + frame * 0.01f; // live edits, no pushes
    EXPECT_EQ(mgr.GetUndoCount(), 0u);
    EXPECT_TRUE(g.End(weight, mgr, "Channel mix weight", "Throttle", apply));

    EXPECT_EQ(mgr.GetUndoCount(), 1u);
    EXPECT_EQ(mgr.GetUndoDescription(), "Channel mix weight, Throttle");
    EXPECT_TRUE(mgr.Undo());
    EXPECT_FLOAT_EQ(weight, 0.25f);
    EXPECT_TRUE(mgr.Redo());
    EXPECT_FLOAT_EQ(weight, 0.85f);
}

TEST(EditGesture, NoChangeMakesNoEntry) {
    UndoRedoManager mgr;
    EditGesture<int> g;
    int v = 5;
    g.Begin(v);
    EXPECT_FALSE(g.End(v, mgr, "Deadzone", "", [&](const int& x) { v = x; }));
    EXPECT_EQ(mgr.GetUndoCount(), 0u);
    EXPECT_FALSE(g.Active());
}

TEST(EditGesture, CancelMakesNoEntry) {
    UndoRedoManager mgr;
    EditGesture<int> g;
    int v = 1;
    g.Begin(v);
    EXPECT_TRUE(g.Active());
    g.Cancel();
    EXPECT_FALSE(g.Active());
    EXPECT_FALSE(g.End(2, mgr, "x", "", [&](const int& x) { v = x; }));
    EXPECT_EQ(mgr.GetUndoCount(), 0u);
}

TEST(EditGesture, SecondBeginKeepsTheFirstValue) {
    UndoRedoManager mgr;
    EditGesture<int> g;
    int v = 1;
    g.Begin(v);
    v = 2;
    g.Begin(v); // ignored while the gesture is active
    v = 3;
    EXPECT_TRUE(g.End(v, mgr, "Value", "", [&](const int& x) { v = x; }));
    EXPECT_TRUE(mgr.Undo());
    EXPECT_EQ(v, 1);
}

TEST(EditGesture, EndWithoutBeginDoesNothing) {
    UndoRedoManager mgr;
    EditGesture<int> g;
    int v = 0;
    EXPECT_FALSE(g.End(1, mgr, "x", "", [&](const int& x) { v = x; }));
    EXPECT_EQ(mgr.GetUndoCount(), 0u);
}

TEST(EditGesture, TwoGesturesAreTwoEntriesAndANewOneClearsRedo) {
    UndoRedoManager mgr;
    EditGesture<int> g;
    int v = 0;
    auto apply = [&](const int& x) { v = x; };
    g.Begin(v); v = 1; g.End(v, mgr, "A", "", apply);
    g.Begin(v); v = 2; g.End(v, mgr, "B", "", apply);
    EXPECT_EQ(mgr.GetUndoCount(), 2u);
    mgr.Undo();
    EXPECT_TRUE(mgr.CanRedo());
    g.Begin(v); v = 9; g.End(v, mgr, "C", "", apply);
    EXPECT_FALSE(mgr.CanRedo());
}

TEST(EditGesture, DescribeEditOmitsAnEmptyTarget) {
    EXPECT_EQ(DescribeEdit("Range", "Steering"), "Range, Steering");
    EXPECT_EQ(DescribeEdit("Range", ""), "Range");
}
