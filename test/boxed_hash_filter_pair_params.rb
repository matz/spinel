# reject!, select! and the other Hash filters on a Hash a block fills, held
# in a slot that may also hold an Array: |k, v| binds the key and the value.
h = {}
[1, 2].each { |k| h[k] = k * 10 }
h = [nil] if ARGV.size > 99
h.reject! { |k, v| p [k, v]; v == 20 }
p h
h.select! { |k, v| p [k, v]; v == 10 }
p h
g = {}
g = {}
[1, 2, 3].each { |k| g[k] = k * 10 }
g = [nil] if ARGV.size > 99
p g.reject { |k, v| v == 20 }
p g.select { |k, v| v > 10 }
p g.filter { |k, v| v > 10 }
g.keep_if { |k, v| v < 30 }
p g
r = g.delete_if { |k, v| v == 10 }
p r, g
p g.reject! { |k, v| v == 99 }
p g.select! { |k, v| true }
