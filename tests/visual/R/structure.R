# Structural checks for data renderers. Each returns list(status, note) with
# status "ok", "warn" or "fail".

parse_json_file <- function(f) {
  txt <- rawToChar(readBin(f, "raw", file.size(f)))
  Encoding(txt) <- "UTF-8"
  tryCatch(list(doc = jsonlite::fromJSON(txt, simplifyVector = FALSE)),
           error = function(e) list(error = conditionMessage(e)))
}

# Structural issues that correspond to known bugs.
json_known_issues <- c("rect lacks fill" = "rect has no fill field")

# Fields a draw call needs to be reproduced faithfully.
json_required <- list(
  page = c("id", "w", "h", "scale", "fill", "clips", "draw_calls"),
  rect = c("clip_id", "x", "y", "w", "h", "fill", "line"),
  circle = c("clip_id", "x", "y", "r", "fill", "line"),
  line = c("clip_id", "x0", "y0", "x1", "y1", "line"),
  polyline = c("clip_id", "points", "line"),
  polygon = c("clip_id", "points", "fill", "line"),
  path = c("clip_id", "points", "nper", "fill", "line", "rule"),
  text = c("clip_id", "x", "y", "rot", "hadj", "col", "str", "font_family",
           "fontsize", "weight", "italic"),
  raster = c("clip_id", "x", "y", "w", "h", "rot", "raster", "interpolate")
)

check_json <- function(f, expected) {
  p <- parse_json_file(f)
  if (!is.null(p$error)) {
    return(list(status = "fail", note = paste("invalid JSON:", first_line(p$error))))
  }
  doc <- p$doc
  issues <- character()
  miss <- setdiff(json_required$page, names(doc))
  if (length(miss)) issues <- c(issues, paste("page lacks", toString(miss)))
  missing_by_type <- list()
  for (dc in doc$draw_calls) {
    req <- json_required[[dc$type]]
    if (is.null(req)) {
      issues <- c(issues, paste("unknown type", dc$type))
      next
    }
    m <- setdiff(req, names(dc))
    if (length(m)) missing_by_type[[dc$type]] <- union(missing_by_type[[dc$type]], m)
  }
  for (t in names(missing_by_type)) {
    issues <- c(issues, sprintf("%s lacks %s", t, toString(missing_by_type[[t]])))
  }
  strs <- unlist(lapply(doc$draw_calls, function(dc) if (dc$type == "text") dc$str))
  if (!is.null(expected) && !setequal_multi(strs, expected)) {
    issues <- c(issues, "text strings differ from expected")
  }
  if (!length(issues)) {
    return(list(status = "ok", note = sprintf("%d draw calls", length(doc$draw_calls))))
  }
  # a warning made only of known issues is attributed to them
  known <- json_known_issues[issues]
  list(status = "warn", note = paste(issues, collapse = "; "),
       known = if (!anyNA(known)) paste(unique(known), collapse = "; ") else "")
}

check_meta <- function(f, json_file) {
  p <- parse_json_file(f)
  if (!is.null(p$error)) {
    # The known defect is bare `clips:` / `draw_calls:` keys. Attribute the
    # failure to it only when quoting those keys makes the text valid JSON.
    txt <- rawToChar(readBin(f, "raw", file.size(f)))
    fixed <- gsub("([{,][[:space:]]*)(clips|draw_calls)([[:space:]]*:)", "\\1\"\\2\"\\3", txt)
    repaired <- !identical(fixed, txt) &&
      tryCatch({
        jsonlite::fromJSON(fixed, simplifyVector = FALSE)
        TRUE
      }, error = function(e) FALSE)
    return(list(status = "fail", note = paste("invalid JSON:", first_line(p$error)),
                known = if (repaired) "invalid JSON (unquoted keys)" else ""))
  }
  miss <- setdiff(c("id", "w", "h", "scale", "clips", "draw_calls"), names(p$doc))
  if (length(miss)) return(list(status = "fail", note = paste("lacks", toString(miss))))
  if (!is.na(json_file)) {
    j <- parse_json_file(json_file)
    if (is.null(j$error) && length(j$doc$draw_calls) != p$doc$draw_calls) {
      return(list(status = "fail", note = "draw_calls count differs from JSON"))
    }
  }
  list(status = "ok", note = "")
}

check_strings <- function(f, expected) {
  txt <- rawToChar(readBin(f, "raw", file.size(f)))
  Encoding(txt) <- "UTF-8"
  got <- if (nzchar(txt)) strsplit(txt, "\n", fixed = TRUE)[[1]] else character()
  if (is.null(expected)) {
    return(list(status = "ok", note = sprintf("%d strings (no expectation)", length(got))))
  }
  if (setequal_multi(got, expected)) return(list(status = "ok", note = ""))
  missing <- setdiff(expected, got)
  list(status = "fail", note = paste("missing:", toString(utils::head(missing, 3))))
}

setequal_multi <- function(a, b) identical(sort(enc2utf8(a)), sort(enc2utf8(b)))

first_line <- function(x) substr(strsplit(x, "\n")[[1]][1], 1, 160)

# Expected strings of one page: a list holds one entry per page.
expected_strings <- function(case, page) {
  s <- case$strings
  if (is.list(s)) s[[page]] else s
}
