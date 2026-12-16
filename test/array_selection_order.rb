begin
  p [1].fetch_values(2, (puts "later"; 0))
rescue IndexError => e
  p e.message
end
a = [1]
p a.fetch_values(2, a.length) { |i| a << 9; i }
b = [1, 2]
p b.values_at(0, (b[0] = 7; 1))
p b.fetch_values(0, (b[0] = 8; 1)) { :unused }

a = [1, 2, 3]
indices = [0, 2]
p a.fetch_values(*indices, 1)
p a.fetch_values(*indices, 4) { |i| -i }
p a.values_at(*indices, (indices[0] = 1; 2))

p [1, 2, 3].fetch_values(4.5, 1) { |i| [i, i.class] }
keys = [4, 5]
p [1].fetch_values(*keys) { |i| keys[1] = 0; i }
