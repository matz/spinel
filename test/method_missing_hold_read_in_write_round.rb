# A receiver whose classes include ones with a method_missing that calls
# super is held (`__ugrp = y`) ahead of the split's method_missing arm. The
# round that re-types the method's locals read that hold as unknown, so the
# arm found no method that round; in a large program (view_component) the
# method's return then went back and forth between Dec and a boxed value
# until the round cap. This program takes the same path, and its arms must
# still answer what CRuby does.
class Opts
  def initialize; @h = {}; end
  def method_missing(name, *args)
    return super if name == :zap
    return @h[:got] = args[0] if name == :put
    @h[name] || (args.size > 5 ? Slot.new : Opts.new)
  end
  def respond_to_missing?(n, p = false) = true
end
class Slot
  def method_missing(name, *args)
    return super if name == :zap
    args.size > 3 ? Opts.new : nil
  end
  def respond_to_missing?(n, p = false) = true
end
class Dec
  def initialize(v); @v = v; end
  attr_reader :v
  def add(o, p) = o.v > 1000 ? Opts.new : Dec.new(@v + o.v)
  def div(o, p) = o.is_a?(Dec) ? Dec.new(@v / o.v) : Dec.new(@v / 2)
  def shift(e) = Dec.new(@v * e)
  def mult(o, p) = Dec.new(@v * o)
  def sqrt(prec)
    ex = 2
    x = shift(ex)
    y = Dec.new(1)
    [3, 2, 1].reverse_each do |p|
      y = y.add(x.div(y, p), p).div(2, p)
    end
    y.shift(ex).mult(1, prec)
  end
end
r = Dec.new(8).sqrt(3)
p r.class, r.v
r = Dec.new(5000).sqrt(3)
p r.class, r.foo(1).class, r.put(7), r.got
