# spinel: share
# `defined?(super)` in an exception subclass's `==` keeps seeing the
# builtin method when Object#== is not reopened.

class P < StandardError; end
class C < P
  def ==(o) = defined?(super)
end
x = C.new("a")
p x == x
class P
  def ==(o) = o.equal?(1)
end
p x == 1
class P
  undef ==
end
p x == x
