# A def on another class before the def fires that class's hook, which loads
# the subclass: CRuby raises NameError at the alias.
def load_file(path) = require(path)
load_file(ARGV[0]) if ARGV[0]
require_relative "alias_inherited_def_after_other_hook/base"
p Sub.new.saved
