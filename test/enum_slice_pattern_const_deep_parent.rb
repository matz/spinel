# spinel: not-cruby -- a path of two segments under a call in the pattern of slice_after/slice_before leaves the eager to_a route unused and raises NoMethodError, where CRuby returns []
module Outer
  module Inner
    VALUE = 2
  end
end

def outer_clearing(source, flag = false)
  source.clear
  Outer
end

source = [1, 2, 3]
begin
  p source.each.slice_before(outer_clearing(source)::Inner::VALUE).to_a
rescue NoMethodError => e
  p e.class
end

source2 = [1, 2, 3]
begin
  p source2.each.slice_after(outer_clearing(source2, true)::Inner::VALUE).to_a
rescue NoMethodError => e
  p e.class
end

source3 = [1, 2, 3]
begin
  p source3.each.slice_after(outer_clearing(source3)::Inner::VALUE..3).to_a
rescue NoMethodError => e
  p e.class
end
