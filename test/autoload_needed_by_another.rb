# The second autoload's file needs the first's constant, so the first loads
# ahead of it. Its registration always runs, and so does its load: the class
# it opens is the superclass, beside another module's class of the name.
require_relative "autoload_needed_by_another/parser"
require_relative "autoload_needed_by_another/conv"
p Doc::Conv::Doc.superclass, Doc::Conv::Doc.new.convert
p Doc::Parser::Base.new.name, Doc::Conv.tool
# the one that needs it stands under a condition: the first loads all the same
require_relative "autoload_needed_by_another/plug"
p Plug::Base.new.name, defined?(Plug::Extra)
