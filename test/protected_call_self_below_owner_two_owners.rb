# A superclass method may run on a self that can call only the reader.
# Exercise the error class and receiver state for conditional and arithmetic
# writes. conditional_write_protected_owners.rb also checks which half of
# a conditional assignment fails and when the RHS runs.
class Base
  def or_w(o) = (o.slot ||= 7)
  def and_w(o) = (o.slot &&= 7)
  def plus_w(o) = (o.slot += 7)
  def stmt_w(o)
    o.slot ||= 7
    :done
  end
  def nested_w(o) = (o.kid.slot ||= 5)
  def self_w(o) = (o.slot ||= o.slot)
  def inval_w(o) = (o.slot ||= (o.slot = 9; 3))
  def pub_w(o) = (o.pubr ||= 1)
  def same_or(o) = (o.both ||= 7)
  def same_and(o) = (o.both &&= 7)
  def same_plus(o) = (o.both += 7)
  def same_self(o) = (o.both ||= o.both)
  def same_inval(o) = (o.both ||= (o.both = 9; 3))
end

class Lazy < Base
  def kid = (@kid ||= Deep.new(nil))
  attr_reader :pubr

  protected
  attr_reader :slot
  attr_accessor :both
end

class Deep < Lazy
  def initialize(v) = (@slot = @both = v)
  def show = [@slot, @both, @pubr]

  protected
  attr_writer :slot, :pubr
end

def row(label, target)
  r = begin
    yield.inspect
  rescue NoMethodError => e
    e.class
  end
  puts "#{label}: #{r} -> #{target.show.inspect}"
end

# two owners, or a public reader: raises where CRuby raises
[Base.new, Lazy.new].each do |who|
  t = Deep.new(nil); row("#{who.class} or_w nil", t) { who.or_w(t) }
  t = Deep.new(nil); row("#{who.class} stmt_w nil", t) { who.stmt_w(t) }
  t = Deep.new(1); row("#{who.class} and_w 1", t) { who.and_w(t) }
  t = Deep.new(1); row("#{who.class} plus_w 1", t) { who.plus_w(t) }
  t = Deep.new(nil); row("#{who.class} nested_w", t.kid) { who.nested_w(t) }
  t = Deep.new(nil); row("#{who.class} self_w nil", t) { who.self_w(t) }
  t = Deep.new(nil); row("#{who.class} inval_w nil", t) { who.inval_w(t) }
end
t = Deep.new(nil); row("Base pub_w nil", t) { Base.new.pub_w(t) }

# both halves protected in Lazy: open to a Lazy or Deep self
[Base.new, Lazy.new, Deep.new(0)].each do |who|
  %i[same_or same_and same_plus same_self same_inval].each do |m|
    [nil, 1].each do |init|
      t = Deep.new(init)
      row("#{who.class} #{m} #{init.inspect}", t) { who.send(m, t) }
    end
  end
end
