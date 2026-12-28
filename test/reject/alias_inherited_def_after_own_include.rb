# The class's own class method include, called in its body before the def,
# loads the subclass: CRuby raises NameError at the alias.
def load_file(path) = require(path)
load_file(ARGV[0]) if ARGV[0]
require_relative "alias_inherited_def_after_own_include/base"
p Sub.new.saved
