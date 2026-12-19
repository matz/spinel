# All arguments run before the first lookup or error.
h = {1 => 3}
p h.values_at(1, (h[1] = 5; 1))
begin
  h.fetch_values(2, (puts "second"; 1))
rescue KeyError => e
  p e.key, e.receiver.equal?(h)
end

# A missing key is passed intact. A stored nil is still a hit.
names = {a: nil, b: 2}
keys = [:a, "b", :b]
p names.fetch_values(*keys, 3) { |k| k }
p names.fetch_values(:missing, :b) {}

d = Hash.new { |_, k| p k; 9 }
d[1] = 5
p d.values_at(2, (puts "key"; 1), :two, nil)

# The same operation on a missing key can shift an Integer or append
# to an Array. Its use alone does not determine the parameter's type.
p h.fetch_values(2, 3) { |k| k << 1 }
p h.fetch_values([], [:x]) { |k| k << 1 }

# Even with no keys, the ignored block pass must be evaluated.
p h.values_at(1, &(puts "one"; nil))
p h.values_at(&(puts "empty"; nil))
