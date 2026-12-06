# Per-platform baselines: status, content status and the three measures of
# every result.
#
# A result regressed when
# - its status or its content status got worse (see status_rank; ok to
#   error, skipped or missing counts too), or
# - one measure grew beyond its margin:
#   differing pixels (bad_px) by max(one blob area, 10%),
#   unblurred pixels (sharp) by max(sharp_min, 10%),
#   blob centers (blob) by max(4 * scale + 1, 10%).
# One blob, (4 * scale + 1)^2 px, is the smallest defect the comparison is
# designed to report, and sharp_min is the smallest thin-feature defect, so
# smaller changes are below its resolution; 4 * scale + 1 blob centers are
# one new blob about twice the minimum size. The 10% absorbs proportional
# drift when a tool update (fonts, anti-aliasing) moves every differing pixel
# a little. Tracking sharp and blob separately means a new thin or small
# defect in a cell that is already minor or diff (for example one with a
# known bug) still regresses. Improvements use the same margins.

baseline_fields <- c("case", "column", "page", "status", "content", "score", "bad_px",
                     "sharp", "blob")

read_baseline <- function(file) {
  if (!file.exists(file)) return(NULL)
  b <- utils::read.csv(file, stringsAsFactors = FALSE)
  if (!all(baseline_fields %in% names(b))) {
    warning("baseline ", file, " has an old format and is ignored", call. = FALSE)
    return(NULL)
  }
  b
}

write_baseline <- function(res, file) {
  dir.create(dirname(file), showWarnings = FALSE)
  b <- res[res$status != "missing", baseline_fields]
  b$score <- round(b$score, 3)
  utils::write.csv(b, file, row.names = FALSE)
}

baseline_margins <- function(base, scale) {
  list(bad_px = pmax((4 * scale + 1)^2, 0.1 * base$bad_px),
       sharp = pmax(sharp_min(scale), 0.1 * base$sharp),
       blob = pmax(4 * scale + 1, 0.1 * base$blob))
}

# Adds baseline_status, baseline_score and change ("regressed", "improved",
# or "new" for results the baseline lacks); appends "missing" rows for
# baseline results of the cases and columns that were run but produced no
# such result (for example a page that disappeared).
apply_baseline <- function(res, base, scale) {
  res$baseline_status <- NA_character_
  res$baseline_score <- NA_real_
  res$change <- ""
  if (is.null(base)) return(res)
  key <- function(d) paste(d$case, d$column, d$page, sep = "\r")
  # only cases and columns of this run (--cases / --renderers)
  base <- base[base$case %in% res$case & base$column %in% res$column, ]
  gone <- base[!key(base) %in% key(res), ]
  if (nrow(gone)) {
    add <- res[rep(NA_integer_, nrow(gone)), ]
    add[, c("case", "column", "page")] <- gone[, c("case", "column", "page")]
    add$group <- res$group[match(gone$case, res$case)]
    add$status <- add$content <- "missing"
    add$note <- "in the baseline but not produced"
    for (n in c("known", "caveat", "warnings", "case_warnings", "change")) add[[n]] <- ""
    res <- rbind(res, add)
  }
  b <- base[match(key(res), key(base)), ]
  res$baseline_status <- b$status
  res$baseline_score <- b$score
  has <- !is.na(b$status)
  m <- baseline_margins(b, scale)
  grew <- function(f) !is.na(res[[f]]) & !is.na(b[[f]]) & res[[f]] > b[[f]] + m[[f]]
  shrank <- function(f) !is.na(res[[f]]) & !is.na(b[[f]]) & res[[f]] < b[[f]] - m[[f]]
  rank <- function(s) status_rank[s]
  status_worse <- rank(res$status) > rank(b$status) | rank(res$content) > rank(b$content)
  status_better <- rank(res$status) < rank(b$status) | rank(res$content) < rank(b$content)
  worse <- has & (status_worse %in% TRUE | grew("bad_px") | grew("sharp") | grew("blob"))
  better <- has & !worse &
    (status_better %in% TRUE | shrank("bad_px") | shrank("sharp") | shrank("blob"))
  res$change[worse] <- "regressed"
  res$change[better] <- "improved"
  res$change[!has] <- "new"
  res
}
