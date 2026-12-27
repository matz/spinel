# A class between makes the aliased class method private: CRuby raises
# NoMethodError at the call.
def load_file(path) = require(path)
load_file(ARGV[0]) if ARGV[0]
require_relative "alias_inherited_private_between/base"
require_relative "alias_inherited_private_between/mid"
require_relative "alias_inherited_private_between/sub"
p Sub.saved
