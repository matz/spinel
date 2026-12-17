# A C-string prefix must never select a fold operator.
begin
  p [1, 2].inject(10, "+\0suffix")
rescue NoMethodError => e
  p e.class, e.receiver, e.args
end
begin
  p [2, 3].reduce(:"**\0suffix")
rescue NoMethodError => e
  p e.class, e.receiver
end
begin
  p [1, 2].reduce(&:"+\0suffix")
rescue NoMethodError => e
  p e.class, e.receiver
end
p [42].reduce("+\0suffix")
p [1, 2].inject(10, "+")
