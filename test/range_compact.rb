# Range#compact is Enumerable's: the members, none of them nil
p (1..7).compact
p (1...1).compact
r = (2..4)
p r.compact
p ("a".."c").compact
p (1..3).compact.map { |x| x * 2 }
p({a: nil, b: 1}.compact)
h = {a: nil, b: 1}
p h.compact
begin
  (1.0..2.0).compact
rescue TypeError => e
  p e
end
