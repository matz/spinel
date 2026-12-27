# A require's path that spells the name of a method the required file
# defines calls no method: a computed require in that method does not run
# ahead of the files after it.
$LOAD_PATH.unshift File.join(__dir__, "require_path_named_like_method")
require "load_all"
require "opts"

class A
  include Opts
end

p A.opts
p respond_to?(:load_all, true)
