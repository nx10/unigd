xmlSVG <- function(code, ...) {
  xml2::read_xml(ugd_render_inline(code, ...))
}

mini_plot <- function(...) graphics::plot(..., axes = FALSE, xlab = "", ylab = "")

# Width of an SVG document, from its root element.
svg_width <- function(svg) {
  root <- regmatches(svg, regexpr("<svg[^>]*>", svg))
  as.numeric(sub('.* width="([^"]*)".*', "\\1", root))
}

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
    grepl(sprintf("(^|;) *%s: *[^;]*", attr), style),
    sub(sprintf(".*(^|;) *%s: *([^;]*).*", attr), "\\2", style),
    NA_character_
  )
}

# The stylesheet rules of an SVG document for selectors in `scope`: values
# named by "<selector without the scope>|<property>".
css_rules <- function(x, scope = ".httpgd") {
  css <- gsub("\\s+", " ", xml2::xml_text(xml2::xml_find_first(x, "//d1:style")))
  out <- character()
  for (rule in regmatches(css, gregexpr("[^{}]+[{][^{}]*[}]", css))[[1]]) {
    sel <- trimws(strsplit(sub("[{].*", "", rule), ",")[[1]])
    sel <- sel[startsWith(sel, paste0(scope, " "))]
    decl <- trimws(strsplit(sub(".*[{](.*)[}]", "\\1", rule), ";")[[1]])
    decl <- decl[nzchar(decl)]
    for (s in substring(sel, nchar(scope) + 2)) {
      out[paste0(s, "|", trimws(sub(":.*", "", decl)))] <- trimws(sub("^[^:]*:", "", decl))
    }
  }
  out[order(names(out))]
}

# A style property of shapes (svg renderer) as it applies to them: their own
# style, else their style group's if a class of the group makes its children
# inherit it, else the stylesheet's for their element.
shape_style <- function(nodes, prop) {
  if (!inherits(nodes, "xml_nodeset")) nodes <- list(nodes)
  rules <- css_rules(xml2::xml_root(nodes[[1]]))
  own <- function(n) {
    decl <- trimws(strsplit(xml2::xml_attr(n, "style"), ";")[[1]])
    hit <- grep(sprintf("^%s *:", prop), decl, value = TRUE)
    if (length(hit)) trimws(sub("^[^:]*:", "", hit[1])) else NA_character_
  }
  vapply(nodes, function(n) {
    v <- own(n)
    g <- xml2::xml_parent(n)
    cls <- strsplit(xml2::xml_attr(g, "class"), " ")[[1]]
    if (is.na(v) && any(rules[paste0(".", cls, ">*|", prop)] %in% "inherit")) v <- own(g)
    if (is.na(v)) v <- unname(rules[paste0(xml2::xml_name(n), "|", prop)])
    v
  }, "")
}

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
