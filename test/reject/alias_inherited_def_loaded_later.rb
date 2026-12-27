# The aliased method stands in a second body of the parent, which the
# subclass's header does not say has run: CRuby raises NameError at the alias.
def load_file(path) = require(path)
load_file(ARGV[0]) if ARGV[0]
require_relative "alias_inherited_def_loaded_later/base"
require_relative "alias_inherited_def_loaded_later/sub"
require_relative "alias_inherited_def_loaded_later/late"
p Sub.new.react
