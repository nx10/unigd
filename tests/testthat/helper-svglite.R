# httpgd equivalent to svglite::xmlSVG
xmlSVG <- function(code, ...) {
  xml2::read_xml(ugd_render_inline(code, ...))
}

# Helper
# https://github.com/r-lib/svglite/blob/master/tests/testthat/helper-style.R

# Shapes in a run of equal styles carry no style themselves: they inherit it
# from their style group (<g style>).
style_attr <- function(nodes, attr) {
  style <- xml2::xml_attr(nodes, "style")
  parent_style <- function(node) xml2::xml_attr(xml2::xml_parent(node), "style")
  group <- if (inherits(nodes, "xml_nodeset")) {
    vapply(nodes, parent_style, "")
  } else {
    parent_style(nodes)
  }
  style <- ifelse(is.na(style), group, style)
  ifelse(
    grepl(sprintf("%s: [^;]*;", attr), style),
    gsub(sprintf(".*%s: ([^;]*);.*", attr), "\\1", style),
    NA_character_
  )
}

#mini_plot <- function(...) graphics::plot(..., axes = FALSE, xlab = "", ylab = "")

dash_array <- function(...) {
  x <- xmlSVG(mini_plot(1:3, ..., type = "l"))
  dash <- style_attr(xml2::xml_find_first(x, "//d1:polyline"), "stroke-dasharray")
  as.numeric(strsplit(dash, ",")[[1]])
}

# First family of a CSS font-family list, unquoted.
first_family <- function(nodes) {
  fam <- style_attr(nodes, "font-family")
  gsub("^'|'$", "", sub(",.*$", "", fam))
}
