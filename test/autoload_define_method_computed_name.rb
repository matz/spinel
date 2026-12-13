# An autoload's file that holds a define_method of a computed name, in a
# method no one calls: the definer could make a method of any name, an
# `autoload` too, but a method the source does not name `autoload` is not
# looked for. The file loads as it does through require.
autoload :AdmcExample, File.join(__dir__, "autoload_define_method_computed_name", "example")
puts AdmcExample
require File.join(__dir__, "autoload_define_method_computed_name", "required")
puts AdmcRequired

module AdmcOuter
  autoload :Inner, File.join(__dir__, "autoload_define_method_computed_name", "inner")
end
p AdmcOuter::Inner.new.respond_to?(:made)
