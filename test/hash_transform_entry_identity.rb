k = [1]
h = {k => 1}
h.transform_values! { |v| k << 2; v + 10 }
p h.values
k = [1]
h = {k => 1}
h.transform_values!.each { |v| k << 2; v + 10 }
p h.values

h = {a: 1}
begin
  h.transform_values!.each { h.clear; h.freeze; 4 }
rescue FrozenError
  p :frozen
end
p h

h = {a: [1, 2]}
p h.transform_values! { |(a, b)| break({z: a + b}) }
p h
