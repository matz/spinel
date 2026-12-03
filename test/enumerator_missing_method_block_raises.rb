# A method neither Enumerator nor Object has, called with a block on an
# Enumerator, is CRuby's NoMethodError where it runs, its receiver the
# Enumerator.
begin
  (1..3).each.each_index { |i| p i }
rescue NoMethodError => e
  p e.message
end
begin
  [1].each.each_index { }
rescue NoMethodError => e
  p e.message, e.receiver.class, e.name
end
begin
  x = (1..3).each.each_index { }
  p x
rescue NoMethodError => e
  p e.message
end
p (1..3).each.each_with_index { }
p [1, 2].each.map { |v| v * 2 }
