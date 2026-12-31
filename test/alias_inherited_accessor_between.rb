# An accessor of a class between answers the aliased name: CRuby writes @foo.
def load_file(path) = require(path)
load_file(ARGV[0]) if ARGV[0]
require_relative "alias_inherited_accessor_between/base"
require_relative "alias_inherited_accessor_between/mid"
require_relative "alias_inherited_accessor_between/sub"
s = Sub.new
s.put(3)
p s.foo
