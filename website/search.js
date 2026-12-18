"use strict";

const input = document.getElementById("manual-query");
const statusLine = document.getElementById("search-status");
const results = document.getElementById("search-results");
const entries = JSON.parse(document.getElementById("manual-search-index").textContent);
const normalize = (value) => value.toLowerCase().replaceAll("_", " ");

function renderResults() {
    const query = normalize(input.value.trim());
    results.replaceChildren();
    if (!query) {
        statusLine.textContent = "Enter a term to search the manual.";
        return;
    }
    const words = query.split(/\s+/);
    const matches = entries.filter(([title, , page]) => {
        const text = normalize(title + " " + page);
        return words.every((word) => text.includes(word));
    });
    matches.sort(([left], [right]) =>
        Number(normalize(right).startsWith(query)) - Number(normalize(left).startsWith(query)));
    const shown = matches.slice(0, 30);
    statusLine.textContent = matches.length
        ? `Showing ${shown.length} of ${matches.length} matches.`
        : "No matching pages or headings.";
    for (const [title, url, page] of shown) {
        const row = document.createElement("li");
        const link = document.createElement("a");
        link.href = url;
        link.textContent = title;
        row.append(link);
        if (page) {
            const context = document.createElement("small");
            context.textContent = page;
            row.append(context);
        }
        results.append(row);
    }
}

input.addEventListener("input", renderResults);
renderResults();
