# spinel: gc-stress
# A method inlined at a block call declares its locals in the caller, and a
# local its closure captures is a heap cell there. The cell is made where the
# closure takes it, as the caller's own are: the block form of
# each_with_index (whose blockless arm's Enumerator captures `recv`) and a
# user method with the same shape make no cell per call. Where the closure
# does run, it gets its cell and keeps it after the call returns: made where
# the closure takes it (Reg#reg called as a statement), or on entry where the
# inlined body is a value.

class Bag
  def initialize(a) = (@a = a)

  def each_pair
    if block_given?
      i = 0
      while i < @a.size
        yield @a[i], i
        i += 1
      end
      self
    else
      recv = @a
      Enumerator.new do |y|
        recv.each_with_index { |x, j| y << [x, j] }
      end
    end
  end

  def counter(k)
    base = k
    if k > 0
      yield base
      -> { base += 1 }
    else
      base
    end
  end
end

class Reg
  def reg
    n = 10
    if block_given?
      yield n
    else
      @cb = -> { n += 1 }
    end
    nil
  end

  def fire = @cb.call
end

class Caps
  def each_cap(n)
    acc = 0.0
    cnt = nil
    tag = n.even? ? :even : "odd"
    if block_given?
      n.times { |i| yield i }
      nil
    else
      [-> { acc += 1.5; acc }, -> { cnt = (cnt || 0) + 1 }, -> { tag }]
    end
  end
end

# no cell: the capturing arms do not run here
def ewi_sum(a)
  s = 0.0
  a.each_with_index { |x, i| s += x * i }
  s
end

def pair_sum(b)
  s = 0.0
  b.each_pair { |x, i| s += x * i }
  s
end

# the closures run, after their call returned
def enum_of(a) = a.each_with_index
def pairs_of(b) = b.each_pair

def counters(b)
  out = []
  3.times { |i| out << b.counter(i + 1) { |v| v } }
  out
end

def guarded(w)
  out = []
  4.times do |k|
    begin
      t = 0
      w.each_cap(k) { |i| t += i }
      out << t
      raise "boom #{k}" if k == 2
    rescue => ex
      out << ex.message
    end
  end
  out
end

def caps_of(w) = w.each_cap(3)

def register(r)
  r.reg
  r.reg { |v| v }
  nil
end

b = Bag.new([1.0, 2.0, 3.0])
p ewi_sum([1.0, 2.0, 3.0, 4.0])
p pair_sum(b)

e = enum_of([3, 4, 5])
pe = pairs_of(b)
cs = counters(b)
ls = caps_of(Caps.new)
reg = Reg.new
register(reg)
junk = []
3000.times { |i| junk << "s#{i}" * 3 }
GC.start
p e.to_a
p e.next
p pe.to_a
p cs.map(&:call)
p cs.map(&:call)
p guarded(Caps.new)
p ls[0].call, ls[0].call, ls[1].call, ls[1].call, ls[2].call
p Caps.new.each_cap(4).map(&:call)
p reg.fire, reg.fire
