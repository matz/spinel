# The class between undefines the method: CRuby raises NameError at the alias.
def load_file(path) = require(path)
load_file(ARGV[0]) if ARGV[0]
require_relative "alias_inherited_def_undefined_below/base"
require_relative "alias_inherited_def_undefined_below/sub"
p Sub.new.react
