# A module body calls the macros of an autoloaded module, and a method of the
# program requires a file by a computed path whose directory has that file
# among others, one of them with an alias_method of a computed name: that file
# runs no earlier than the call, so it takes nothing from the macros.
$LOAD_PATH.unshift(File.join(__dir__, "autoloaded_macros_beside_computed_require"))
require "mdoc/document"

p Mdoc::Converter.highlighter(:minted)
p Mdoc::Converter.highlighter(:rouge)
p Mdoc::Converter.highlighter(:none)
d = Mdoc::Document.new("x")
p d.to_html
p d.to_text
begin
  d.to_pdf
rescue NameError => e
  p e.class
end
