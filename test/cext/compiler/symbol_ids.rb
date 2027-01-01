# frozen_string_literal: true
require_relative 'symbol_ids'

class SymbolShape
  def initialize(w, h)
    @w = w
    @h = h
  end

  def area = @w * @h
  def scale(x, y) = SymbolShape.new(@w * x, @h * y)
  def each
    yield @w
    yield @h
  end
  def inspect = "#<SymbolShape #{@w}x#{@h}>"

  private

  def secret = :hidden
end

class SymbolReducer
  def _reduce_1(val, _values) = val.sum
  def _reduce_2(val, _values) = val.max
end

shape = SymbolShape.new(2, 3)
p CextSymbolIds.call0(shape, :area)
p CextSymbolIds.call0(shape, :secret)
p CextSymbolIds.call2(shape, :scale, 10, 100)
p CextSymbolIds.call0(shape, "ar#{"ea"}".to_sym)
p CextSymbolIds.iterate(shape, :each)
p CextSymbolIds.literal(shape)
p CextSymbolIds.name_of(:_reduce_2)
reducer = SymbolReducer.new
[:_reduce_1, :_reduce_2].each do |action|
  p CextSymbolIds.call2(reducer, action, [4, 9, 1], [])
end
p CextSymbolIds.call0([3, 1, 2], :reverse)
p CextSymbolIds.call0({a: 1}, :keys)
p CextSymbolIds.call0("text", :upcase)
begin
  CextSymbolIds.call0(shape, :missing_method)
rescue NoMethodError => e
  p e.class
end
p CextSymbolIds.by_id(shape, :area)
[nil, false, true, 7, "area", shape].each do |name|
  begin
    p CextSymbolIds.name_of(name)
  rescue TypeError => e
    p e.message
  end
end
p CextSymbolIds.kinds
p CextSymbolIds.by_kind(shape, 0)
begin
  CextSymbolIds.by_kind(shape, 2)
rescue NoMethodError => e
  p e.class
end
p CextSymbolIds.by_text(shape, "area")
p CextSymbolIds.by_text([3, 1, 2], "sort")
p CextSymbolIds.by_text("text", "up" + "case")
# a name with a NUL is not the method its first part names
[-> { CextSymbolIds.by_text(shape, "area\0junk") }, -> { CextSymbolIds.call0(shape, :"area\0junk") }].each do |call|
  begin
    p call.call
  rescue NoMethodError => e
    p e.class
  end
end
