#pragma once
// The open Poppler document behind a PdfDocument, shared with the page
// renderer's worker threads. One mutex per document: Poppler isn't safe to
// change while another thread renders from it, so renders and edits take turns.
#include <QHash>
#include <QMutex>
#include <memory>

namespace Poppler { class Document; }

struct DocCore
{
    QMutex mutex;
    std::unique_ptr<Poppler::Document> doc;
};

namespace cores
{
/** Register a document for the renderer; returns its id. */
int add(const std::shared_ptr<DocCore> &core);
std::shared_ptr<DocCore> get(int id);
void remove(int id);
}
