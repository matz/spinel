# A Symbol compared against an operand read out of a mixed Array (boxed):
# the operand is a Symbol only at run time, so the comparison orders by
# name when it holds one and answers nil (<=>) or raises (the ordering
# operators) when it holds anything else.
hi = [:abd, "x"][0]
same = [:abc, 1][0]
text = ["abd", :q][0]
none = [nil, :x][0]

p(:abc <=> hi)
p(:abc <=> same)
p(:abd <=> same)
p(:abc <=> text)
p(:abc <=> none)

p(:abc < hi, :abc <= hi, :abc > hi, :abc >= hi)
p(:abc < same, :abc <= same, :abc > same, :abc >= same)
p(:abc.between?(same, hi), :abz.between?(same, hi))
p(:abc.between?(same, :abz), :abc.between?(:abd, hi))

p(:abc == same, :abc != same, :abc.eql?(same), :abc.equal?(same))
p(:abc == hi, :abc.eql?(hi), :abc == text, :abc.eql?(text))

begin
  p(:abc < text)
rescue ArgumentError => e
  p e.message
end
begin
  p(:abc.between?(same, text))
rescue ArgumentError => e
  p e.message
end

sym = :m
p(sym <=> [:n, 2][0], sym <=> [:l, 2][0])
p([:b, :a, [:c, 1][0]].sort)
