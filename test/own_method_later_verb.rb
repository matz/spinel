# A later body's `def method`, with no argument or a rest parameter, leaves Object#method to the calls before it.
class Req1
  def initialize(m) = @m = m
  def path = "/x"
end
r = Req1.new("GET")
p r.method(:path).call
class Req1
  def method = @m
end
p r.method
class Req2
  def initialize(m) = @m = m
  def path = "/x"
end
r = Req2.new("GET")
p r.method(:path).call
class Req2
  def method(*a) = a.empty? ? @m : super
end
p r.method, r.method(:path).call
class Req3
  attr_reader :v
  def initialize(m) = @m = m
  def path = "/x"
end
class Oth3; def hi = :hi; end
def grab(o, n) = o.method(n).call
r = Req3.new("GET")
p grab(r, :path), grab(Oth3.new, :hi)
class Req3
  def method = @m
end
p r.method, grab(Oth3.new, :hi)
p((grab(r, :path) rescue [$!.class, $!.message]))
