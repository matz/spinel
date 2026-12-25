class D
  def freeze(*a) = super
end
d = D.new
begin
  d.freeze(1)
  puts "no error"
rescue ArgumentError => e
  puts "ArgumentError"
end
class E
  def freeze(x) = super
end
begin
  E.new.freeze(1)
  puts "no error"
rescue ArgumentError
  puts "ArgumentError"
end
class F
  def freeze(*a) = super
end
f = F.new
f.freeze rescue 0
p((f.instance_variable_set(:@z, 1) rescue :frozen))
