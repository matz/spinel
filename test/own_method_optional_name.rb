# A class's own `method` that answers a value with no argument and hands a name on to Object#method by its super: the
# name is a rest parameter's one value or an optional parameter.
class Req1
  def initialize(m) = @m = m
  def path = "/x"
  def method(*a) = a.empty? ? @m : super
end
r = Req1.new("GET")
p r.method, r.method(:path).call
class Req2
  def initialize(m) = @m = m
  def path = "/x"
  def method(n = nil) = n ? super : @m
end
r = Req2.new("GET")
p r.method, r.method(:path).call
class Req3
  def initialize(m) = @m = m
  def path = "/x"
  def method(*args)
    return @m if args.empty?
    super(*args)
  end
end
r = Req3.new("GET")
p r.method, r.method(:path).call
class Req4
  def initialize(m) = @m = m
  def path = "/x"
  def method(name = nil)
    if name
      super(name)
    else
      @m
    end
  end
end
r = Req4.new("GET")
p r.method
p r.method(:path).call
p r.method("path").owner
class Req5
  def initialize(m) = @m = m
  def path = "/x"
  def add(a, b = 1) = a + b
  def method(*args)
    if args.empty?
      @m
    else
      super
    end
  end
end
class Sub5 < Req5
  def only(x) = [:only, x]
end
r = Req5.new("GET")
s = Sub5.new("PUT")
p r.method, r.method(:add).call(3), r.method("path").call, s.method(:only).call(4), s.method
p((r.method(1, 2) rescue [$!.class, $!.message]))
p((r.method(:nope) rescue $!.class))
%w[path add].each { |n| p r.method(n).arity }
p [1, 2].map(&r.method(:add))
xs = [r, s, "str"]
p xs.map { |x| x.is_a?(Req5) ? x.method : x.method(:upcase).call }
class Req6
  def path = "/x"
  def method(n = :path, &b) = super
end
p Req6.new.method.call, Req6.new.method(:path).name
class Q6
  def self.make = 3
  def self.method(n = nil) = n ? super(n) : :cm
end
p Q6.method, Q6.method(:make).call
module M6
  def method(*a) = a.empty? ? :m : super(*a)
end
