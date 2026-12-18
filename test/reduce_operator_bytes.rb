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
# A symbol literal already has a method ID. For a symbol interned at
# runtime whose name has no ID, CRuby reports the name as a String.
a = [[1, 2], :other][ARGV.size]
begin
  a.inject(10, "+\0dynamic".to_sym)
rescue NoMethodError => e
  p e.name.class, e.name.to_s.bytes, e.receiver, e.args, e.message.include?("+\0dynamic")
end
begin
  a.inject(10, :"+\0literal")
rescue NoMethodError => e
  p e.name.class, e.name.to_s.bytes, e.receiver, e.args
end
# A local operator can lower to a computed send from the fold.
op = "+\0local".to_sym
begin
  a.inject(10, op)
rescue NoMethodError => e
  p e.name.class, e.name.to_s.bytes, e.receiver, e.args
  p e.message.include?("+\0local")
end
