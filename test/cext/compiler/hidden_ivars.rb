# frozen_string_literal: true
require_relative 'hidden_ivars'

class HiddenHolder
  def initialize = @visible = 1
end
h = HiddenHolder.new
p CextHidden.stashed?(h)
p CextHidden.fetch(h)
CextHidden.stash(h, [1, "two"])
p CextHidden.stashed?(h)
p CextHidden.fetch(h)
p h.instance_variables
p h.inspect.include?("stash")
p h.instance_variable_get(:@visible)
CextHidden.keep(h)
GC.start
junk = []
1000.times { |i| junk << "x#{i}" * 10 }
GC.start
p CextHidden.fetch_kept(h)
other = HiddenHolder.new
p CextHidden.fetch(other)
p CextHidden.stashed?(other)
frozen = HiddenHolder.new.freeze
begin
  CextHidden.stash(frozen, 1)
rescue FrozenError => e
  p e.class
end
p CextHidden.names(h)
p CextHidden.names(other)
p CextHidden.names(1)
class MaskedHolder
  def initialize = @real = nil
  def instance_variables = [:masked]
end
masked = MaskedHolder.new
p masked.instance_variables, CextHidden.names(masked)
# assignments that only the listing from C observes
class Listed
  @x = nil
  @y = 2
end
p CextHidden.names(Listed)
@top = 1
@unset = nil
p CextHidden.names(self)
class Ordered
  def a = (@a = 1; self)
  def b = (@b = 2; self)
end
p CextHidden.names(Ordered.new.a.b)
p CextHidden.names(Ordered.new.b.a)
