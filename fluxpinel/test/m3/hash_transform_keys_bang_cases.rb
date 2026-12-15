a = "k"
b = "k".dup
h = {}.compare_by_identity
h[a] = 1
h[b] = 2
r = h.transform_keys!({})
p r.size, r.compare_by_identity?, r.values

h = {a: 1, b: 2}
seen = []
h.transform_keys!({}) { |k| seen << k; h.delete(:b); k }
p seen, h

h = {a: 1, b: 2}
begin
  h.transform_keys!({a: :x}) { raise "boom" }
rescue => e
  puts "#{e.class}: #{e.message}"
end
p h

h = {a: 1}
begin
  h.transform_keys!({}) { h.freeze; :z }
rescue => e
  puts "#{e.class}: #{e.message}"
end
p h, h.frozen?
