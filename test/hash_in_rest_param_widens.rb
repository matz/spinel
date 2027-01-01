# The Hashes that a `*rest` or a `**opts` gathers take a key or a value of another kind that an iteration stores
def opts0(**o)
  o.each_value { |h| h["s"] = 1 }
  o
end
p opts0(x: { k: 2 })
def opts1(**o)
  o.each { |k, h| h["s"] = 1 }
  o
end
p opts1(x: { k: 2 })
def opts2(**o)
  o.values.each { |h| h["s"] = 1 }
  o
end
p opts2(x: { k: 2 })
def list3(*r)
  r.each { |h| h["s"] = 1 }
  r
end
p list3({ k: 2 }, { j: 1 })
def first4(*r)
  r[0]["s"] = 1
  r
end
p first4({ k: 2 })
def arr4(*r)
  r.each { |a| a << "s" }
  r
end
p arr4([1], [2])
def list5(*r)
  r.each { |h| h["s"] = 1 }
  r
end
a = [{ k: 2 }, { j: 1 }]
p list5(*a), a
b = { z: 1 }
list5(b)
p b
class R5
  def initialize(*rows) = @rows = rows
  def mark = @rows.each { |h| h["m"] = true }
  attr_reader :rows
end
x = R5.new({ a: 1 })
x.mark
p x.rows
def outer6(**o) = inner6(**o)
def inner6(**o)
  o.each_value { |h| h[1] = "one" }
  o
end
p outer6(x: { k: 2 }, y: { k: "s" })
def each_pair_of6(**o)
  o.each_pair { |k, h| h[k.to_s] = k }
  o.map { |k, h| h.size }
end
p each_pair_of6(q: { a: 1 })
def nested6(*r)
  r.each_with_index { |h, i| h[i] = "i" }
  r.first
end
p nested6({ k: 2 })
class R7
  def initialize(*rows, **opts)
    @rows = rows
    @opts = opts
  end
  def mark
    @rows.each { |h| h["m"] = true }
    @rows[0]["n"] = 1
    @opts.each_value { |h| h["o"] = 2 }
    self
  end
  attr_reader :rows, :opts
end
x = R7.new({ a: 1 }, { b: 2 }, k: { c: 3 }).mark
p x.rows, x.opts
h = { z: 1 }
R7.new(h).mark
p h
