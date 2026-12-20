h = {a: 1, b: 2}
h.transform_values! { |v| h.delete(:a) if v == 2; v * 2 }
p h
k = {a: 1, b: 2}
walk = k.transform_values!
walk.each { |v| k.delete(:a) if v == 2; v * 2 }
p k

# Delete the current entry. The next one must still be visited.
h = {a: 1, b: 2}
h.transform_values! { |v| h.delete(:a); p v; v * 2 }
p h[:a], h[:b], h.size
k = {a: 1, b: 2}
walk = k.transform_values!
walk.each { |v| k.delete(:a); p v; v * 2 }
p k[:a], k[:b], k.size

h = {a: 1, b: 2}
begin
  h.transform_values! { |v| h[:z] = 4; v * 2 }
rescue RuntimeError => e
  p e.message
end
p h
