# Per-platform baselines: status and score of every result.
#
# A result regressed when its status got worse (see status_rank, so ok to
# error, skipped or missing counts too) or when its number of differing
# pixels grew by more than max(one blob area, 10% of the baseline count).
# One blob, (4 * scale + 1)^2 px, is the smallest defect the comparison is
# designed to report, so smaller changes are below its resolution; the 10%
# absorbs proportional drift when a tool update (fonts, anti-aliasing) shifts
# every differing pixel a little. Improvements use the same margins.

read_baseline <- function(file) {
  if (!file.exists(file)) return(NULL)
  b <- utils::read.csv(file, stringsAsFactors = FALSE)
  if (!all(c("case", "column", "page", "status", "bad_px") %in% names(b))) return(NULL)
  b
}

write_baseline <- function(res, file) {
  dir.create(dirname(file), showWarnings = FALSE)
  b <- res[res$status != "missing", c("case", "column", "page", "status", "score", "bad_px")]
  b$score <- round(b$score, 3)
  utils::write.csv(b, file, row.names = FALSE)
}

baseline_margin <- function(base_px, scale) pmax((4 * scale + 1)^2, 0.1 * base_px)

# Adds baseline_status, baseline_score and change; appends "missing" rows for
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
    add$expect <- res$expect[match(gone$case, res$case)]
    add$status <- add$content <- "missing"
    add$note <- "in the baseline but not produced"
    for (n in c("known", "caveat", "warnings", "case_warnings")) add[[n]] <- ""
    res <- rbind(res, add)
  }
  i <- match(key(res), key(base))
  res$baseline_status <- base$status[i]
  res$baseline_score <- base$score[i]
  base_px <- base$bad_px[i]
  rank_now <- status_rank[res$status]
  rank_base <- status_rank[res$baseline_status]
  margin <- baseline_margin(base_px, scale)
  worse <- !is.na(rank_base) & (rank_now > rank_base |
    (rank_now == rank_base & !is.na(res$bad_px) & !is.na(base_px) &
       res$bad_px > base_px + margin))
  better <- !is.na(rank_base) & !worse & (rank_now < rank_base |
    (!is.na(res$bad_px) & !is.na(base_px) & res$bad_px < base_px - margin))
  res$change[worse] <- "regressed"
  res$change[better] <- "improved"
  res
}
