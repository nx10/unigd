# HTML report and markdown summary.

html_escape <- function(x) {
  x <- gsub("&", "&amp;", x, fixed = TRUE)
  x <- gsub("<", "&lt;", x, fixed = TRUE)
  x <- gsub(">", "&gt;", x, fixed = TRUE)
  gsub("\"", "&quot;", x, fixed = TRUE)
}

tool_version <- function(path, args) {
  if (!nzchar(path)) return("not found")
  v <- tryCatch(suppressWarnings(system2(path, args, stdout = TRUE, stderr = TRUE)),
                error = function(e) "")
  paste(basename(path), v[1])
}

environment_info <- function(tools, scale) {
  sans <- tryCatch(systemfonts::match_fonts("sans")$path, error = function(e) "?")
  c(
    Platform = paste(R.version$platform, utils::osVersion),
    R = R.version.string,
    unigd = as.character(utils::packageVersion("unigd")),
    Reference = paste("ragg", utils::packageVersion("ragg")),
    rsvg = if (tools$rsvg) paste("rsvg", utils::packageVersion("rsvg"), "librsvg", rsvg::librsvg_version()) else "not installed",
    Chrome = if (tools$chrome) tryCatch(basename(chromote::find_chrome()), error = function(e) "?") else "not available",
    Ghostscript = tool_version(tools$gs, "--version"),
    LaTeX = tool_version(tools$latex, "--version"),
    `Sans font` = basename(sans),
    Scale = as.character(scale),
    Date = format(Sys.time(), "%Y-%m-%d %H:%M %Z")
  )
}

status_order <- c("ok", "minor", "diff", "size", "warn", "fail", "unsupported", "error",
                  "skipped", "missing")
bad_status <- c("minor", "diff", "size", "warn", "fail", "error", "missing")

known_rows <- function(res) {
  k <- res[nzchar(res$known), ]
  if (!nrow(k)) return(k)
  # judged on the content, so a size mismatch does not count as a sighting
  k$confirmed <- k$content %in% bad_status |
    (k$status == "size" & grepl(tikz_units_bug, k$known, fixed = TRUE))
  k
}

# Results to look at: non-ok ones no known bug explains, and every result
# that got worse than its baseline (a known bug explains only its baseline).
# A tag that only explains the size (the TikZ unit bug) leaves a bad content
# status unexplained.
unexplained_rows <- function(res) {
  supported <- res$expect == "supported"
  untagged <- res$status %in% bad_status & !nzchar(res$known)
  size_only <- res$status == "size" & res$known == tikz_units_bug &
    res$content %in% bad_status
  res[((untagged | size_only) & supported) | res$change %in% "regressed", ]
}

fmt_score <- function(s) ifelse(is.na(s), "", sprintf("%.2f%%", s))

with_caveat <- function(note, caveat) {
  ifelse(!nzchar(caveat), note, ifelse(nzchar(note), paste0(note, "; ", caveat), caveat))
}

write_report <- function(res, cases, columns, env, out_dir, tol_ok, tol_minor) {
  col_ids <- vapply(columns, `[[`, "", "id")
  h <- character()
  add <- function(...) h <<- c(h, paste0(...))

  add('<!doctype html><html lang="en"><head><meta charset="utf-8">')
  add('<meta name="viewport" content="width=device-width, initial-scale=1">')
  add('<title>unigd visual report</title><style>', report_css, '</style></head><body>')
  add('<header><h1>unigd visual regression report</h1>')
  add('<p class="lede">Every case is drawn by the reference device (ragg) and by each unigd renderer. ',
      'Vector output is rasterized, both images are blurred slightly and compared; the score is the ',
      sprintf('percentage of pixels that still differ (ok &le; %.1f%%, minor &le; %.1f%%). ', tol_ok, tol_minor),
      'A solid block of differing pixels, or a thin feature that is missing or added (blue in the ',
      'diff images, found without blurring), makes a result at least minor. Red pixels mark ',
      'blurred differences. <b>size</b> means the output size differs from the reference by more ',
      'than one pixel; the content status is shown next to it.</p>')
  add('<dl class="env">')
  for (n in names(env)) add('<div><dt>', html_escape(n), '</dt><dd>', html_escape(env[[n]]), '</dd></div>')
  add('</dl></header><main>')

  # Summary: status counts per column
  add('<section><h2>Summary</h2><div class="scroll"><table class="summary"><thead><tr><th>column</th>')
  for (s in status_order) add('<th><span class="badge s-', s, '">', s, '</span></th>')
  add('<th>median score</th></tr></thead><tbody>')
  for (cid in col_ids) {
    r <- res[res$column == cid, ]
    add('<tr><th>', html_escape(cid), '</th>')
    for (s in status_order) {
      n <- sum(r$status == s)
      add('<td>', if (n) n else '<span class="muted">0</span>', '</td>')
    }
    add('<td>', fmt_score(stats::median(r$score[r$expect == "supported"], na.rm = TRUE)), '</td></tr>')
  }
  add('</tbody></table></div>')
  for (col in columns) {
    if (!is.null(col$caveat)) {
      add('<p class="muted"><b>', html_escape(col$id), '</b>: ', html_escape(col$caveat), '</p>')
    }
  }

  k <- known_rows(res)
  if (nrow(k)) {
    add('<h3>Known bugs</h3><div class="scroll"><table class="list"><thead><tr><th>case</th><th>column</th>',
        '<th>known bug</th><th>status</th><th>score</th><th>observed</th></tr></thead><tbody>')
    for (i in seq_len(nrow(k))) {
      add('<tr><td><a href="#', k$case[i], '">', k$case[i], '</a></td><td>', html_escape(k$column[i]),
          '</td><td>', html_escape(k$known[i]), '</td><td><span class="badge s-', k$status[i], '">',
          k$status[i], '</span></td><td>', fmt_score(k$score[i]), '</td><td>',
          if (k$confirmed[i]) "confirmed" else '<span class="muted">not visible</span>', '</td></tr>')
    }
    add('</tbody></table></div>')
  }
  u <- unexplained_rows(res)
  add('<h3>Differences without a known bug (', nrow(u), ')</h3>')
  if (nrow(u)) {
    add('<div class="scroll"><table class="list"><thead><tr><th>case</th><th>page</th><th>column</th>',
        '<th>status</th><th>score</th><th>note</th></tr></thead><tbody>')
    u <- u[order(u$case, u$column), ]
    for (i in seq_len(nrow(u))) {
      add('<tr><td><a href="#', u$case[i], '">', u$case[i], '</a></td><td>', u$page[i], '</td><td>',
          html_escape(u$column[i]), '</td><td><span class="badge s-', u$status[i], '">', u$status[i],
          '</span></td><td>', fmt_score(u$score[i]), '</td><td>',
          html_escape(with_caveat(u$note[i], u$caveat[i])), '</td></tr>')
    }
    add('</tbody></table></div>')
  }
  add('</section>')

  add('<section><h2>Results</h2><label class="toggle"><input type="checkbox" id="hideok"> ',
      'hide cells that are ok</label>')
  for (g in unique(vapply(cases, `[[`, "", "group"))) {
    add('<h3 class="group">', html_escape(g), '</h3><div class="scroll"><table class="grid"><thead><tr>',
        '<th class="case">case</th><th>reference</th>')
    for (cid in col_ids) add('<th>', html_escape(cid), '</th>')
    add('</tr></thead><tbody>')
    for (case in Filter(function(c) c$group == g, cases)) {
      rc <- res[res$case == case$name, ]
      for (p in sort(unique(rc$page))) {
        rp <- rc[rc$page == p, ]
        ref <- rp$reference[1]
        add('<tr id="', case$name, if (p > 1) paste0("-p", p), '"><th class="case"><code>', case$name, '</code>',
            if (max(rc$page) > 1) paste0(' <span class="muted">page ', p, '</span>'),
            if (case$expect == "unsupported") ' <span class="badge s-unsupported">engine feature</span>',
            '<p>', html_escape(case$desc), '</p>',
            if (nzchar(rp$case_warnings[1] %||% "")) {
              paste0('<p class="warn">warnings: ', html_escape(rp$case_warnings[1]), '</p>')
            },
            '</th>')
        add('<td class="ref">', if (!is.na(ref)) img_tag(ref, "reference") else "", '</td>')
        for (cid in col_ids) {
          r <- rp[rp$column == cid, ]
          if (!nrow(r)) {
            add('<td></td>')
            next
          }
          cls <- paste0("cell s-", r$status, if (r$status == "ok") " is-ok")
          add('<td class="', cls, '" title="', html_escape(r$note), '">')
          add('<div class="head"><span class="badge s-', r$status, '">', r$status, '</span> ',
              if (r$status == "size") paste0('<span class="badge s-', r$content, '">', r$content, '</span> '),
              fmt_score(r$score),
              if (nzchar(r$change)) {
                paste0(' <span class="badge ch-', r$change, '" title="baseline: ',
                       r$baseline_status, ' ', fmt_score(r$baseline_score), '">', r$change, '</span>')
              },
              '</div>')
          if (!is.na(r$output)) add(img_tag(r$output, "output"), img_tag(r$diff, "diff"))
          if (nzchar(r$known)) add('<div class="known">known: ', html_escape(r$known), '</div>')
          if (nzchar(r$note)) add('<div class="note">', html_escape(r$note), '</div>')
          if (nzchar(r$warnings)) add('<div class="warn">warnings: ', html_escape(r$warnings), '</div>')
          if (!is.na(r$raw)) add('<div class="raw"><a href="', r$raw, '">raw</a></div>')
          add('</td>')
        }
        add('</tr>')
      }
    }
    add('</tbody></table></div>')
  }
  add('</section></main><script>', report_js, '</script></body></html>')
  writeLines(h, file.path(out_dir, "index.html"), useBytes = TRUE)
}

img_tag <- function(src, alt) {
  sprintf('<a href="%s" target="_blank"><img loading="lazy" class="%s" src="%s" alt="%s"></a>',
          src, alt, src, alt)
}

summary_markdown <- function(res, env) {
  m <- c("## unigd visual regression", "",
         paste0("unigd ", env[["unigd"]], ", ", env[["Platform"]], ", Ghostscript: ",
                env[["Ghostscript"]], ", LaTeX: ", env[["LaTeX"]]), "",
         "| column | ok | minor | diff | size | unsupported | error | skipped | warn/fail | missing |",
         "|---|---|---|---|---|---|---|---|---|---|")
  for (cid in unique(res$column)) {
    r <- res[res$column == cid, ]
    n <- function(s) sum(r$status %in% s)
    m <- c(m, sprintf("| %s | %d | %d | %d | %d | %d | %d | %d | %d | %d |", cid, n("ok"),
                      n("minor"), n("diff"), n("size"), n("unsupported"), n("error"),
                      n("skipped"), n(c("warn", "fail")), n("missing")))
  }
  k <- known_rows(res)
  if (nrow(k)) {
    # one row per known bug, split from combined tags
    kk <- do.call(rbind, lapply(seq_len(nrow(k)), function(i) {
      data.frame(bug = strsplit(k$known[i], "; ")[[1]], case = k$case[i],
                 confirmed = k$confirmed[i])
    }))
    m <- c(m, "", "### Known bugs", "",
           "| known bug | results where visible | cases where visible |", "|---|---|---|")
    for (b in unique(kk$bug)) {
      r <- kk[kk$bug == b, ]
      vis <- unique(r$case[r$confirmed])
      m <- c(m, sprintf("| %s | %d/%d | %s |", gsub("|", "\\|", b, fixed = TRUE),
                        sum(r$confirmed), nrow(r),
                        if (length(vis)) paste(utils::head(vis, 8), collapse = ", ") else "none"))
    }
  }
  u <- unexplained_rows(res)
  m <- c(m, "", sprintf("### Differences without a known bug: %d", nrow(u)))
  if (nrow(u)) {
    u <- u[order(-ifelse(is.na(u$score), 101, u$score)), ]
    u <- utils::head(u, 60)
    note <- with_caveat(u$note, u$caveat)
    m <- c(m, "", "| case | column | status | score | note |", "|---|---|---|---|---|",
           sprintf("| %s | %s | %s | %s | %s |", u$case, u$column, u$status, fmt_score(u$score),
                   gsub("|", "\\|", substr(note, 1, 140), fixed = TRUE)))
  }
  reg <- res[res$change == "regressed", ]
  if (nrow(reg)) {
    m <- c(m, "", sprintf("### Regressions against baseline: %d", nrow(reg)), "",
           sprintf("- %s / %s p%d: %s %s (baseline %s %s)", reg$case, reg$column, reg$page,
                   reg$status, fmt_score(reg$score), reg$baseline_status,
                   fmt_score(reg$baseline_score)))
  }
  w <- unique(res[nzchar(res$case_warnings), c("case", "case_warnings")])
  cw <- unique(res[nzchar(res$warnings), c("case", "column", "warnings")])
  if (nrow(w) || nrow(cw)) {
    m <- c(m, "", "### Warnings", "",
           if (nrow(w)) sprintf("- %s: %s", w$case, w$case_warnings),
           if (nrow(cw)) sprintf("- %s / %s: %s", cw$case, cw$column, cw$warnings))
  }
  m
}

report_css <- '
:root { --bg:#fbfbfa; --fg:#1d1d1f; --muted:#6b6b70; --line:#e2e2e0; --card:#fff;
  --ok:#1f7a3f; --minor:#9a6700; --diff:#c62828; --unsup:#4b5f8a; --err:#7a1020; --skip:#8a8a8a; }
@media (prefers-color-scheme: dark) { :root { --bg:#151517; --fg:#e8e8ea; --muted:#9a9aa0;
  --line:#2d2d31; --card:#1d1d20; --ok:#4cc27a; --minor:#e0a526; --diff:#ff6b6b; --unsup:#8fa6dc;
  --err:#ff8095; --skip:#8a8a8a; } }
* { box-sizing: border-box; }
body { margin:0; background:var(--bg); color:var(--fg); font:14px/1.45 system-ui, sans-serif; }
header, main { padding: 16px 24px; max-width: 100%; }
h1 { font-size: 22px; margin: 8px 0; } h2 { font-size: 18px; margin-top: 28px; }
h3 { font-size: 15px; margin-top: 22px; } .lede { max-width: 70ch; color: var(--muted); }
.env { display:flex; flex-wrap:wrap; gap:6px 20px; margin:12px 0; font-size:12px; }
.env div { display:flex; gap:6px; } .env dt { color:var(--muted); } .env dd { margin:0; }
.scroll { overflow-x:auto; border:1px solid var(--line); border-radius:6px; background:var(--card); }
table { border-collapse: collapse; font-size: 12px; }
th, td { border-bottom:1px solid var(--line); padding:6px 8px; text-align:left; vertical-align:top; }
table.summary td { text-align:right; font-variant-numeric: tabular-nums; }
.grid th.case { position: sticky; left: 0; background: var(--card); width: 190px; min-width:190px; z-index:1; }
.grid th.case p { font-weight: normal; color: var(--muted); margin: 4px 0 0; white-space: normal; }
.grid td { min-width: 150px; }
.grid img { display:block; width:150px; height:auto; margin-top:4px; border:1px solid var(--line);
  background: repeating-conic-gradient(#ccc 0% 25%, #fff 0% 50%) 50% / 12px 12px; }
.badge { display:inline-block; padding:0 6px; border-radius:9px; font-size:11px; font-weight:600;
  color:#fff; background:var(--skip); }
.s-ok { --c: var(--ok); } .s-minor, .s-warn { --c: var(--minor); } .s-diff, .s-fail { --c: var(--diff); }
.s-unsupported { --c: var(--unsup); } .s-error { --c: var(--err); } .s-skipped { --c: var(--skip); }
.s-size { --c: var(--diff); } .s-missing { --c: var(--err); }
.badge[class*="s-"] { background: var(--c); }
td.cell { border-top: 3px solid var(--c, transparent); }
.ch-regressed { background: var(--diff); } .ch-improved { background: var(--ok); }
.known { color: var(--minor); margin-top: 4px; max-width: 150px; }
.warn { color: var(--err); margin-top: 4px; max-width: 150px; word-break: break-word; }
th.case p.warn { max-width: none; }
.note, .raw { color: var(--muted); margin-top: 4px; max-width: 150px; word-break: break-word; }
.muted { color: var(--muted); } a { color: inherit; }
.toggle { display:inline-block; margin: 4px 0 8px; }
body.hide-ok td.is-ok img { display: none; }
@media (max-width: 600px) { header, main { padding: 12px 16px; } }
'

report_js <- '
document.getElementById("hideok").addEventListener("change", function (e) {
  document.body.classList.toggle("hide-ok", e.target.checked);
});
'
