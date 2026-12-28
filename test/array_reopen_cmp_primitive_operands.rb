# Reopened Array#<=> and Hash#<=> calling orig_cmp with primitive operands
# (Integer, nil, false, Symbol, Float) do not recurse infinitely.
class Array
  alias orig_cmp <=>
  def <=>(other)
    return nil if other == :none
    return 0 if other == :match
    orig_cmp(other)
  end
end

class Hash
  alias orig_cmp <=>
  def <=>(other)
    return nil if other == :none
    return 0 if other == :hmatch
    orig_cmp(other)
  end
end

a = [1, 2]
h = { a: 1 }
p [a <=> 2, a <=> nil, a <=> false, a <=> :sym, a <=> 1.5, a <=> :match, a <=> [1, 2], a <=> [1, 3]]
p [h <=> 2, h <=> nil, h <=> false, h <=> :sym, h <=> 1.5, h <=> :hmatch]

# Boxed receivers through sp_poly_cmp
[a, h].each do |x|
  p [x <=> 2, x <=> nil, x <=> false, x <=> :sym, x <=> 1.5, x <=> :match, x <=> :hmatch]
end
