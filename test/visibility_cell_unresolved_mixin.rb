# A send of a computed name may reach a class that includes a module the
# program does not define (its file never loads) and an autoloaded module
# with a module_function: the visibility of that module's method is asked
# where the send runs, and is written with each of its definitions.
$LOAD_PATH.unshift File.join(__dir__, "visibility_cell_unresolved_mixin")
require "vcukit"
d = VcuKit::Document.new("a")
begin
  d.to_text
rescue NoMethodError => e
  puts e.message
end
p d.instance_variable_get(:@root)
