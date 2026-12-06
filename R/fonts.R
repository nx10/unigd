# fonts.r
# from: https://github.com/r-lib/svglite/blob/master/R/fonts.R

r_font_faces <- c("plain", "bold", "italic", "bolditalic", "symbol")

#' @importFrom systemfonts font_info
match_family <- function(font, bold = FALSE, italic = FALSE) {
  font_info(
    font, 
    weight = if (bold) "bold" else "normal", 
    italic = italic
  )$family[1]
}

validate_aliases <- function(system_fonts, user_fonts) {
  system_fonts <- compact(lapply(system_fonts, compact))
  user_fonts <- compact(lapply(user_fonts, compact))

  system_fonts <- lapply(system_fonts, validate_system_alias)
  user_fonts <- ilapply(user_fonts, validate_user_alias)

  aliases <- c(names(system_fonts), names(user_fonts))
  if (any(duplicated(aliases))) {
    stop("Cannot supply both system and font alias", call. = FALSE)
  }

  list(
    system = system_fonts,
    user = user_fonts
  )
}

validate_system_alias <- function(alias) {
  if (!is_scalar_character(alias)) {
    stop("System fonts must be scalar character vector", call. = FALSE)
  }

  matched <- match_family(alias)
  if (alias != matched) {
    warning(
      call. = FALSE,
      "System font `",
      alias,
      "` not found. ",
      "Closest match: `",
      matched,
      "`"
    )
  }
  matched
}

is_user_alias <- function(x) {
  is.list(x) &&
    (is_scalar_character(x$file) || is_scalar_character(x$ttf)) &&
    (is_scalar_character(x$alias) || is_scalar_character(x$name))
}

validate_user_alias <- function(default_name, family) {
  if (!all(names(family) %in% r_font_faces)) {
    stop(
      "Faces must contain only: ",
      paste(sprintf("`%s`", r_font_faces), collapse = ", "),
      call. = FALSE
    )
  }

  is_alias_object <- vapply_lgl(family, is_user_alias)
  is_alias_plain <- vapply_lgl(family, is_scalar_character)

  is_valid_alias <- is_alias_object | is_alias_plain
  if (any(!is_valid_alias)) {
    stop(
      call. = FALSE,
      "The following faces are invalid for `",
      default_name,
      "`: ",
      paste0(names(family)[!is_valid_alias], collapse = ", ")
    )
  }

  names <- ifelse(is_alias_plain, default_name, family)
  names <- lapply_if(names, is_alias_object, function(obj) {
    obj$alias %||% obj$name
  })
  files <- lapply_if(family, is_alias_object, function(obj) {
    obj$file %||% obj$ttf
  })

  file_exists <- vapply_lgl(files, file.exists)
  if (any(!file_exists)) {
    missing <- unlist(files)[!file_exists]
    stop(
      call. = FALSE,
      "Could not find font file: ",
      paste0(missing, collapse = ", ")
    )
  }

  zip(list(name = names, file = files))
}

# Glyph ids of single characters in a font file (0: not in the font), or NULL
# if they cannot be looked up. Called by the device for font fallback.
glyph_ids <- function(chars, path, index) {
  tryCatch(
    as.integer(systemfonts::glyph_info(chars, path = path, index = index)$index),
    error = function(e) NULL
  )
}

# Whether systemfonts draws bitmap glyphs (colour emoji) as the device reads
# them: by column, since 1.3.3. Called by the device.
systemfonts_glyph_images <- function() {
  package_version(getNamespaceVersion("systemfonts")) >= "1.3.3"
}

#' CSS for web fonts
#'
#' The CSS rules that [ugd()] writes into the style block of SVG output for
#' `web_fonts`. Use it to add the fonts once to an HTML page that inlines
#' portable SVGs (`svgp`), which have no style block, as the viewer of
#' 'httpgd' does. Family names are looked up as in [ugd()]. Passing the result
#' as `web_fonts` to [ugd()] gives the same SVG output without looking them up
#' again. Pass it alone, not together with other `web_fonts` elements: it
#' starts with `@import` rules, which must precede all other rules.
#'
#' The CSS is meant for the content of a `<style>` element set through the
#' DOM (e.g. `textContent`), not for pasting into HTML: URLs are escaped, but
#' `@import` and `@font-face` rules from `web_fonts` are kept as they are.
#'
#' @param web_fonts Web fonts, as in [ugd()].
#'
#' @return A string with the CSS rules, `""` if there are none.
#'
#' @export
#'
#' @examples
#' ugd_web_fonts_css("https://fonts.googleapis.com/css2?family=Roboto")
ugd_web_fonts_css <- function(web_fonts = getOption("unigd.web_fonts", list())) {
  validate_web_fonts(web_fonts)
}

# CSS rules for `web_fonts`, as 'svglite' writes them.
#' @importFrom systemfonts fonts_as_import
validate_web_fonts <- function(web_fonts) {
  css <- lapply(web_fonts, function(font) {
    if (!is_scalar_character(font) || is.na(font)) {
      stop(
        "`web_fonts` must contain strings or `svglite::font_face()` objects",
        call. = FALSE
      )
    }
    font <- trimws(font)
    if (!nzchar(font)) {
      return(NULL)
    }
    if (grepl("^@(import|font-face)", font, ignore.case = TRUE)) {
      return(font)
    }
    if (grepl("^<link", font, ignore.case = TRUE)) {
      warning(
        "Web fonts should not be specified as link tags. ",
        "Use either `@import` or a bare URL",
        call. = FALSE
      )
      return(NULL)
    }
    urls <- if (grepl("^(https?://|data:)", font, ignore.case = TRUE)) {
      font
    } else {
      family_imports(font)
    }
    if (length(urls) > 0) paste0("@import url(\"", css_string(urls), "\");")
  })
  css <- unlist(css)
  if (length(css) == 0) {
    return("")
  }
  # @import rules must precede all other rules
  is_import <- grepl("^@import", css, ignore.case = TRUE)
  paste0("    ", c(css[is_import], css[!is_import]), collapse = "\n")
}

# Import URLs for a font family. Looks the family up online (and embeds it
# if it is not found there), so a failure only drops this font.
family_imports <- function(family) {
  urls <- tryCatch(
    fonts_as_import(family, type = "url"),
    error = function(e) {
      warning(
        "Could not look up web font `", family, "`, it is left out: ",
        conditionMessage(e),
        call. = FALSE
      )
      character()
    }
  )
  urls[nzchar(urls)]
}

# Contents of a double quoted CSS string.
css_string <- function(x) {
  x <- gsub("([\\\\\"])", "\\\\\\1", x, perl = TRUE)
  x <- gsub("[\n\r\f]", "\\\\a ", x, perl = TRUE)
  # so a URL can not close an HTML <style> element
  gsub("<", "\\3C ", x, fixed = TRUE)
}
