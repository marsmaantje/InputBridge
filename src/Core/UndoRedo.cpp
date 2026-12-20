#include "UndoRedo.h"

UndoRedoManager::UndoRedoManager(size_t maxHistorySize)
    : m_maxHistorySize(maxHistorySize)
{
}

UndoRedoManager::History& UndoRedoManager::Active() {
    return m_histories[m_activeDocument];
}

const UndoRedoManager::History* UndoRedoManager::ActiveIfAny() const {
    const auto it = m_histories.find(m_activeDocument);
    return it == m_histories.end() ? nullptr : &it->second;
}

void UndoRedoManager::ExecuteCommand(std::unique_ptr<ICommand> command) {
    if (!command) {
        return;
    }

    // Execute the command
    command->Execute();

    History& h = Active();

    // Add to undo stack
    h.undo.push_back(std::move(command));

    // Clear redo stack when new command is executed
    h.redo.clear();

    // Trim undo stack if it exceeds max size
    TrimUndoStack();
}

bool UndoRedoManager::Undo() {
    History& h = Active();
    if (h.undo.empty()) {
        return false;
    }

    // Get command from undo stack
    std::unique_ptr<ICommand> command = std::move(h.undo.back());
    h.undo.pop_back();

    // Undo the command
    command->Undo();

    // Move to redo stack
    h.redo.push_back(std::move(command));

    return true;
}

bool UndoRedoManager::Redo() {
    History& h = Active();
    if (h.redo.empty()) {
        return false;
    }

    // Get command from redo stack
    std::unique_ptr<ICommand> command = std::move(h.redo.back());
    h.redo.pop_back();

    // Re-execute the command
    command->Execute();

    // Move back to undo stack
    h.undo.push_back(std::move(command));

    return true;
}

bool UndoRedoManager::CanUndo() const {
    const History* h = ActiveIfAny();
    return h && !h->undo.empty();
}

bool UndoRedoManager::CanRedo() const {
    const History* h = ActiveIfAny();
    return h && !h->redo.empty();
}

std::string UndoRedoManager::GetUndoDescription() const {
    const History* h = ActiveIfAny();
    if (!h || h->undo.empty()) {
        return "";
    }
    return h->undo.back()->GetDescription();
}

std::string UndoRedoManager::GetRedoDescription() const {
    const History* h = ActiveIfAny();
    if (!h || h->redo.empty()) {
        return "";
    }
    return h->redo.back()->GetDescription();
}

void UndoRedoManager::Clear() {
    // Clears the whole history of the active document only.
    ClearDocument(m_activeDocument);
}

size_t UndoRedoManager::GetUndoCount() const {
    const History* h = ActiveIfAny();
    return h ? h->undo.size() : 0;
}

size_t UndoRedoManager::GetRedoCount() const {
    const History* h = ActiveIfAny();
    return h ? h->redo.size() : 0;
}

void UndoRedoManager::SetActiveDocument(const std::string& id) {
    m_activeDocument = id;
}

const std::string& UndoRedoManager::GetActiveDocument() const {
    return m_activeDocument;
}

void UndoRedoManager::ClearDocument(const std::string& id) {
    m_histories.erase(id);
}

void UndoRedoManager::TrimUndoStack() {
    History& h = Active();
    while (h.undo.size() > m_maxHistorySize) {
        h.undo.pop_front();
    }
}
