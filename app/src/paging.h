// List paging math, kept separate so it can be unit-tested without InkView.
#pragma once

namespace ui {

// How many rows of `rowHeight` fit into `availableHeight` (never less than minRows).
inline int rowsPerPage(int availableHeight, int rowHeight, int minRows = 1) {
    if (rowHeight <= 0) return minRows;
    int rows = availableHeight / rowHeight;
    return rows < minRows ? minRows : rows;
}

// Number of pages for `items` with `perPage` rows (always at least 1).
inline int pageCount(int items, int perPage) {
    if (perPage <= 0) return 1;
    if (items <= 0) return 1;
    int pages = (items + perPage - 1) / perPage;
    return pages < 1 ? 1 : pages;
}

// Keeps the current page inside [0, pages-1].
inline int clampPage(int page, int pages) {
    if (pages < 1) return 0;
    if (page < 0) return 0;
    if (page >= pages) return pages - 1;
    return page;
}

// First item index shown on the page.
inline int firstIndex(int page, int perPage) { return page * perPage; }

} // namespace ui
