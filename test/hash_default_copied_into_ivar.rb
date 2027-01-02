# A Hash parameter kept in an instance variable as a copy, or beside a literal, takes any key stored through the reader.
class Dup
  attr_reader :m
  def initialize(m: {}) = @m = m.dup
end
d = Dup.new
d.m["a"] = 1
d.m[:b] = "x"
p d.m, Dup.new.m
h = { q: 1 }
e = Dup.new(m: h)
e.m["y"] = 2
p e.m, h

class OrEmpty
  attr_reader :m
  def initialize(m = nil) = @m = m || {}
end
h = { q: 1 }
o = OrEmpty.new(h)
o.m["y"] = 2
p o.m, h, OrEmpty.new.m

class OrAssigned
  attr_reader :m
  def initialize(m = nil)
    m ||= {}
    @m = m
  end
end
a = OrAssigned.new
a.m["a"] = 1
a.m[2] = :two
p a.m, OrAssigned.new({ q: 1 }).m

class Copied
  attr_reader :m, :n, :rest
  def initialize(m = {}, n: nil, **rest)
    m = m.dup
    @m = m
    @n = n.nil? ? { z: 0 } : n.merge(z: 1)
    @rest = rest
  end
end
c = Copied.new
c.m["a"] = 1
c.n["b"] = 2
c.rest["c"] = 3
p c.m, c.n, c.rest
c = Copied.new({ q: 1 }, n: { r: 2 }, s: 3)
c.m["a"] = 1
c.n["b"] = 2
c.rest["c"] = 3
p c.m, c.n, c.rest

class FromOptions
  attr_reader :m, :n
  def initialize(opts = {})
    @m = opts.fetch(:m, {})
    @n = opts[:n] || {}
  end
end
f = FromOptions.new({ m: { q: 1 }, n: { r: 1 } })
f.m["y"] = 2
f.n["z"] = 3
p f.m, f.n, FromOptions.new.n

# a frozen constant handed over, and a copy of it stored into
class FromConst
  attr_reader :m
  def initialize(m) = @m = m.dup
end
BASE = { q: 1 }.freeze
k = FromConst.new(BASE)
k.m["a"] = 1
p k.m, BASE, FromConst.new({ "s" => 1 }).m

# through a subclass that hands on its arguments
class Part < OrEmpty
  def initialize(z, *a) = super(*a)
end
s = Part.new(1, { k: 1 })
s.m["a"] = 2
p s.m, Part.new(1).m

# keys of one kind alone stay as they are
class Plain
  attr_reader :m
  def initialize(m = {}) = @m = m.dup
end
l = Plain.new
l.m[:a] = 1
p l.m, Plain.new({ z: 1 }).m
