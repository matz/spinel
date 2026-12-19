h = {0 => 0}
k = [1]
h[k] = 10
k[0] = 2
h[k] = 20
h.transform_values! { |v| v == 0 ? (h.delete(0); v) : v + 100 }
p h.size, h[k]; k[0] = 1; p h[k]

h = {0 => 0}
k = [1]
h[k] = 10
k[0] = 2
h[k] = 20
walk = h.transform_values!
walk.each { |v| v == 0 ? (h.delete(0); v) : v + 100 }
p h.size, h[k]; k[0] = 1; p h[k]

# Deleting the yielded occurrence must not update the other one.
h = {0 => 0}
k = [1]
h[k] = 10
k[0] = 2
h[k] = 20
h.transform_values! { |v| h.delete(k) if v == 20; v + 100 }
p h.size, h[k]
k[0] = 1
p h[k]
