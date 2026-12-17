# A C-string prefix must never select a fold operator.
begin
  p [1, 2].inject(10, "+\0suffix")
rescue NoMethodError => e
  p e.class, e.name.to_s.bytes, e.receiver, e.args
end
begin
  p [2, 3].reduce(:"**\0suffix")
rescue NoMethodError => e
  p e.class, e.name.to_s.bytes, e.receiver
end
begin
  p [1, 2].reduce(&:"+\0suffix")
rescue NoMethodError => e
  p e.class, e.name.to_s.bytes, e.receiver
end
p [42].reduce("+\0suffix")
p [1, 2].inject(10, "+")
begin
  p [[1,2],[2,3]].reduce(&:"&\0suffix")
rescue NoMethodError => e
  p e.name.to_s.bytes, e.receiver, e.args
end
begin
  a = [[1,2], :other][ARGV.size]
  p a.inject(10, "+\0suffix")
rescue NoMethodError => e
  p e.name.to_s.bytes, e.receiver, e.args
end
begin
  p [1,"x"].reduce(:+, &:"*\0suffix")
rescue NoMethodError => e
  p e.name.to_s.bytes, e.receiver, e.args
end
