# `o.k ||= v`, `o.k &&= v` and `o.k op= v` write the attribute too: a value
# of another kind than its other writes widens it.
class Slot
  attr_accessor :k
  def initialize(k = nil) = @k = k
end

class Late
  attr_accessor :k
end

o = Late.new
o.k = 1 if ARGV.size > 1
o.k ||= :sym
p o.k
o.k &&= 2.5
p o.k
o.k &&= "text"
p o.k
o.k = nil
p o.k
p(o.k ||= [1, "a"])

class Whole
  attr_accessor :k
end
w = Whole.new
w.k = 1
w.k += 1
p w.k
w.k += 0.5
p w.k

class Ratio
  attr_accessor :k
end
r = Ratio.new
r.k = 1
r.k *= 3r
p r.k

class Kid < Late
end
kids = [Kid.new, Kid.new]
kids.each { |kid| kid.k ||= :kid }
p kids.map(&:k)

class Own
  attr_accessor :k
  def go
    self.k = 1 if ARGV.size > 1
    self.k ||= :own
    k
  end
end
p Own.new.go

Row = Struct.new(:k, :n)
row = Row.new(nil, 1)
row.k ||= :a
row.k &&= 7
row.n -= 0.5
p row

# a Proc or a Symbol for a block
class Mapper
  attr_accessor :by
end
m = Mapper.new
m.by ||= :to_s
p [1].map(&m.by)

class Caller
  attr_accessor :by
end
c = Caller.new
c.by ||= proc { |x| x + 1 }
p [1].map(&c.by)

# a chain, each of its own class
class Link
  attr_accessor :to
end
l = Link.new
l.to ||= Link.new
l.to.to ||= Link.new
p l.to.to.to.nil?

# one kind stays one kind
s = Slot.new
s.k ||= 3
s.k += 1
p s.k
