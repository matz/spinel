# A call on an object of a class whose include may not run, made ahead of
# the program's visibility word on the builtin's method, reaches the public
# builtin method.
module Impl; def upcase = :impl; end
class Y < String
  include Impl if ARGV.size > 5
end
p Y.new("a").upcase
class String; private :upcase; end
p Y.new("c").send(:upcase)
