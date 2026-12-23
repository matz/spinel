# Set#delete and the one-by-one #subtract hash the operand once and
# stay consistent when that hash or an eql? on the way clears,
# replaces, resets, re-identifies or freezes the Set, as CRuby 4.0's do.
require "set"

class Hook
  attr_reader :n
  def initialize(n, &blk)
    @n = n
    @blk = blk
  end
  def hash
    @blk.call if @blk
    @n.hash
  end
  def eql?(o)
    o.is_a?(Hook) && o.n == @n
  end
  def inspect
    "H#{@n}"
  end
end

def hooks(range)
  range.map { |i| Hook.new(i) }
end

def consistent(s)
  s.to_a.all? { |e| s.include?(e) }
end

s = Set.new(hooks(1..12))
s.subtract([Hook.new(1), Hook.new(2) { s.clear }] + hooks(3..7))
p [s.to_a.map { |e| e.n }, s.size, s.empty?, s.include?(Hook.new(9))]

s2 = Set.new(hooks(1..12))
s2.subtract([Hook.new(99) { s2.clear }] + hooks(1..6))
p [s2.to_a.map { |e| e.n }, s2.size, s2.empty?, s2.include?(Hook.new(9))]

s3 = Set.new(hooks(1..12))
s3.subtract([Hook.new(1), Hook.new(2) { s3.replace(hooks(100..101)) }] + hooks(3..7))
p [s3.to_a.map { |e| e.n }, s3.size, s3.include?(Hook.new(100)), consistent(s3)]

s4 = Set.new(hooks(1..12))
s4.subtract([Hook.new(1), Hook.new(2) { s4.compare_by_identity }] + hooks(3..7))
p [s4.compare_by_identity?, s4.to_a.map { |e| e.n }, s4.size]

s5 = Set.new(hooks(1..12))
s5.subtract([Hook.new(1), Hook.new(2) { s5.reset }] + hooks(3..7))
p [s5.to_a.map { |e| e.n }, s5.include?(Hook.new(1)), consistent(s5)]

s6 = Set.new(hooks(1..12))
s6.delete(Hook.new(2) { s6.compare_by_identity })
p [s6.compare_by_identity?, s6.size, consistent(s6)]

s7 = Set.new(hooks(1..12))
s7.delete(Hook.new(2) { s7.reset })
p [s7.size, s7.include?(Hook.new(2)), consistent(s7)]

s8 = Set.new(hooks(1..12))
s8.delete(Hook.new(2) { s8.clear })
p [s8.size, s8.empty?]

s9 = Set.new(hooks(1..12))
s9.delete(Hook.new(2) { s9.replace(hooks(100..101)) })
p [s9.to_a.map { |e| e.n }, s9.size]

# replace adds a fresh object eql? to the one being deleted: CRuby
# hashes first, then probes the current table, so it leaves too.
s10 = Set.new(hooks(1..12))
s10.delete(Hook.new(2) { s10.replace([Hook.new(2), Hook.new(100)]) })
p [s10.to_a.map { |e| e.n }, s10.size]

# A walk-mode Set whose member hash resets the Set on every call still
# loses the member being deleted.
s11 = Set.new(hooks(1..5))
s11.delete(Hook.new(2) { s11.reset })
p [s11.size, s11.include?(Hook.new(2)), consistent(s11)]

s12 = Set.new(hooks(1..5))
s12.subtract([Hook.new(2) { s12.reset }, Hook.new(4)])
p [s12.to_a.map { |e| e.n }, consistent(s12)]

# Freezing inside hash: that deletion completes, the next raises.
s13 = Set.new(hooks(1..12))
begin
  s13.subtract([Hook.new(1), Hook.new(2) { s13.freeze }] + hooks(3..7))
rescue FrozenError
  p :frozen
end
p [s13.size, consistent(s13), s13.include?(Hook.new(1)), s13.include?(Hook.new(5))]

# Each operand element is hashed once, hit or miss.
class Counted
  attr_reader :n
  def initialize(n, calls)
    @n = n
    @calls = calls
  end
  def hash
    @calls << @n
    @n.hash
  end
  def eql?(o)
    o.is_a?(Counted) && o.n == @n
  end
  def inspect
    "C#{@n}"
  end
end

calls = []
cs = Set.new((1..12).map { |i| Counted.new(i, calls) })
calls.clear
cs.delete(Counted.new(3, calls))
cs.delete(Counted.new(99, calls))
p [calls.size, cs.size]
calls.clear
cs.subtract([Counted.new(1, calls), Counted.new(98, calls)])
p [calls.size, cs.size]

# NaN, nil and false members leave by delete in both modes.
n1 = Set[Float::NAN, 1, 2]
n1.delete(Float::NAN)
p [n1.size, n1.include?(Float::NAN)]
n2 = Set[Float::NAN, 1, 2, 3, 4, 5, 6, 7, 8, 9]
n2.delete(Float::NAN)
p [n2.size, n2.include?(Float::NAN)]
n3 = Set[nil, false, 1, 2, 3, 4, 5, 6, 7, 8]
p n3.delete?(nil).nil?, n3.delete?(false), n3.delete?(99).nil?, n3.size

# Deleting during a walk still yields each remaining member once.
w = Set[1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12]
seen = []
w.each { |x| seen << x; w.delete(2) if x == 1 }
p seen

# eql? that changes the Set mid-scan: the scan re-reads @data instead
# of running off the end or deleting a neighbor.
class MutEql
  attr_reader :n
  def initialize(n, on_hash: nil, on_eql: nil)
    @n = n
    @on_hash = on_hash
    @on_eql = on_eql
  end
  def hash
    @on_hash.call(self) if @on_hash
    @n.hash
  end
  def eql?(o)
    @on_eql.call(self, o) if @on_eql
    o.is_a?(MutEql) && o.n == @n
  end
  def inspect
    "E#{@n}"
  end
end

t1 = Set.new((1..12).map { |i| MutEql.new(i) })
t1.delete(MutEql.new(99,
  on_hash: ->(_) { t1.replace((1..5).map { |i| MutEql.new(i) }) },
  on_eql: ->(_, o) { t1.clear if o.is_a?(MutEql) && o.n == 2 }))
p [t1.size, consistent(t1)]

t2 = Set.new((1..5).map { |i| MutEql.new(i) })
m1 = t2.to_a[0]
t2.delete(MutEql.new(3,
  on_hash: ->(_) { t2.reset },
  on_eql: ->(_, o) { t2.delete(m1) if o.is_a?(MutEql) && o.n == 3 }))
p t2.to_a.map { |e| e.n }

# An object whose eql? is always false still leaves by equal? when the
# lookup replaced the index.
class NeverEql
  attr_reader :n
  attr_accessor :armed
  def initialize(n, &blk)
    @n = n
    @blk = blk
    @armed = false
  end
  def hash
    if @armed
      @armed = false
      @blk.call
    end
    @n.hash
  end
  def eql?(_o)
    false
  end
end

t3 = Set.new((1..12).map { |i| MutEql.new(i) })
ne = NeverEql.new(50) { t3.clear; t3.add(ne) }
t3.add(ne)
ne.armed = true
t3.delete(ne)
p [t3.size, t3.include?(ne)]

# eql? that resets on every call: the member still leaves.
resets = 0
t4 = Set.new((1..12).map { |i| MutEql.new(i) })
t4.delete(MutEql.new(3,
  on_hash: ->(_) { t4.reset },
  on_eql: ->(_, _o) { resets += 1; t4.reset }))
p [t4.size, t4.include?(MutEql.new(3)), consistent(t4)]

# A member whose stored hash differs from the operand's hash stays,
# even when eql? says true: the probe skips it, as CRuby's does.
class Broken
  attr_reader :n, :h
  def initialize(n, h)
    @n = n
    @h = h
  end
  def hash
    @h.hash
  end
  def eql?(o)
    o.is_a?(Broken) && o.n == @n
  end
  def inspect
    "B#{@n}"
  end
end

t5 = Set.new([Broken.new(1, 100), Broken.new(2, 200), Broken.new(3, 300), Broken.new(4, 400), Broken.new(5, 500)])
t5.delete(Broken.new(3, 999))
p t5.size

# Walk-mode scans keep their place when eql? adds or deletes members:
# no skipped match, no wrong member, no repeated eql? on one member.
class Key
  attr_reader :id
  def initialize(id, h, &blk)
    @id = id
    @h = h
    @blk = blk
  end
  def hash
    @h.hash
  end
  def eql?(o)
    return @blk.call(o) if @blk
    o.is_a?(Key) && o.id == @id
  end
  def inspect
    "K#{@id}"
  end
end

u1 = Set.new
a1, b1, c1, d1 = Key.new(1, 7), Key.new(2, 7), Key.new(3, 7), Key.new(4, 7)
u1.add(a1); u1.add(b1); u1.add(c1)
u1.delete(Key.new(2, 7) { |e| e.equal?(b1) ? (u1.delete(a1); u1.add(d1); true) : false })
p u1.to_a.map { |e| e.id }

u2 = Set.new
a2, b2, c2 = Key.new(1, 7), Key.new(2, 7), Key.new(3, 7)
u2.add(a2); u2.add(b2); u2.add(c2)
calls2 = []
u2.delete(Key.new(2, 7) { |e| calls2 << e.id; e.equal?(a2) ? (u2.delete(a2); false) : e.equal?(b2) })
p [u2.to_a.map { |e| e.id }, calls2]

u3 = Set.new((1..9).map { |i| Key.new(i, i) })
a3 = Key.new(1, 7)
u3.delete(MutEql.new(99,
  on_hash: ->(_) { u3.replace([a3, nil]) },
  on_eql: ->(_, o) { u3.delete(a3) if o.nil?; o.nil? }))
p u3.to_a.map { |e| e.nil? ? :nil : e.id }

u4 = Set.new((1..9).map { |i| Key.new(i, i) })
a4, b4 = Key.new(1, 7), Key.new(2, 7)
adds = 0
u4.delete(MutEql.new(99,
  on_hash: ->(_) { u4.replace([a4, b4]) },
  on_eql: ->(_, o) {
    if o.equal?(a4)
      adds += 1
      u4.add(Key.new(100 + adds, 7)) if adds <= 2
      false
    else
      o.equal?(b4)
    end
  }))
p [u4.to_a.map { |e| e.id }, adds]

u5 = Set.new([Key.new(1, 7)])
u5_calls = []
u5.delete(Key.new(2, 7) { |e|
  u5_calls << e.id
  u5.replace([Key.new(2, 999)]) if u5_calls.size == 1
  false
})
p [u5.to_a.map { |e| e.id }, u5_calls]

u6 = Set.new([Key.new(1, 7)])
u6_calls = []
u6.delete(Key.new(2, 7) { |e|
  u6_calls << e.id
  u6.replace([Key.new(101, 7)]) if u6_calls.size == 1
  false
})
p [u6.to_a.map { |e| e.id }, u6_calls]

class HashOnce
  attr_reader :calls
  def initialize(&blk)
    @calls = 0
    @blk = blk
  end
  def hash
    @calls += 1
    raise "second hash" if @calls > 1
    @blk.call
    999
  end
  def eql?(o)
    o.equal?(self)
  end
end

c_clear = Set.new((1..12).to_a)
ho = HashOnce.new { c_clear.clear }
c_clear.delete(ho)
p [ho.calls, c_clear.size]

class MatchLiteral
  def initialize(target, &blk)
    @target = target
    @blk = blk
  end
  def hash
    @blk.call
    @target.hash
  end
  def eql?(o)
    o.equal?(@target)
  end
end

m_nil = Set.new([nil, false] + (1..10).to_a)
m_nil.delete(MatchLiteral.new(nil) { m_nil.reset })
p [m_nil.size, m_nil.include?(nil), consistent(m_nil)]

m_false = Set.new([nil, false] + (1..10).to_a)
m_false.delete(MatchLiteral.new(false) { m_false.reset })
p [m_false.size, m_false.include?(false), consistent(m_false)]
