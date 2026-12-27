# A builtin module that a class below the guard class prepends answers the
# name for that class's objects: the plan's answer stays.
class Array; private :first; end
module Impl; def first = "impl"; end
class Y < Array
  include Impl if ARGV.size > 5
end
class Z < Y; prepend Enumerable; end
p Z.method_defined?(:first)
p Z.public_method_defined?(:first)
