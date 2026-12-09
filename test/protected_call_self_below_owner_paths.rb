# A protected method of a subclass, called from a superclass's method, runs
# for a self that is an instance of the subclass and raises NoMethodError for
# any other self, also where the call is an attribute write as a statement or
# a yielding method's call whose body is inlined. A protected call in the
# receiver (`o.pkid.deep(1)`) or an argument of another runs by its own test
# of self, ahead of the outer call's raise.
$log = []
class Base
  def set(o)
    o.slot = 7
    nil
  end
  def peek(o)
    o.items { 1 }
    nil
  end
  def ex(o) = (x = o.items { 2 }; x)
  def blk(o) = ([o].each { |x| x.slot = 5 }; nil)
  def chain(o) = (o.slot = o.items { 3 })
  def p1(outer, inner) = outer.deep(inner.tick)
  def p2(o) = o.kid.deep(1)
  def p3(a, b) = a.deep(b.deep(a.tick))
  def p4(o) = o.pkid.deep(1)
end

class Lazy < Base
  def initialize = (@slot = 0; @seen = [])
  def show = [@slot, @seen]
  def kid = ($log << :kid; Deep.new)

  protected
  attr_accessor :slot
  def items
    @seen << yield
    @seen.size
  end
  def tick = ($log << :tick; 1)
  def pkid = ($log << :pkid; Deep.new)
end

class Deep < Lazy
  protected
  def deep(x) = ($log << :deep; x)
end

def row(label, o)
  r = begin
    yield.inspect
  rescue NoMethodError => e
    e.class
  end
  puts "#{label}: #{r} #{o.show.inspect}"
end

[Base.new, Lazy.new, Deep.new].each do |s|
  o = Lazy.new; row("#{s.class} set", o) { s.set(o) }
  o = Lazy.new; row("#{s.class} peek", o) { s.peek(o) }
  o = Lazy.new; row("#{s.class} ex", o) { s.ex(o) }
  o = Lazy.new; row("#{s.class} blk", o) { s.blk(o) }
  o = Lazy.new; row("#{s.class} chain", o) { s.chain(o) }
end

[Base.new, Lazy.new, Deep.new].each do |s|
  $log = []; r = begin; s.p1(Deep.new, Lazy.new).inspect; rescue NoMethodError => e; e.class; end
  puts "#{s.class} p1: #{r} #{$log.inspect}"
  $log = []; r = begin; s.p2(Lazy.new).inspect; rescue NoMethodError => e; e.class; end
  puts "#{s.class} p2: #{r} #{$log.inspect}"
  $log = []; r = begin; s.p3(Deep.new, Deep.new).inspect; rescue NoMethodError => e; e.class; end
  puts "#{s.class} p3: #{r} #{$log.inspect}"
  $log = []; r = begin; s.p4(Lazy.new).inspect; rescue NoMethodError => e; e.class; end
  puts "#{s.class} p4: #{r} #{$log.inspect}"
end
