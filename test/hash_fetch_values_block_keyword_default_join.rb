# fetch_values with a block whose keyword parameter has a default a write
# in the body joins: the parameter holds either.
h = {1=>7}
p h.fetch_values(1) { |k: [puts("default")]| begin; rescue StandardError; k = "e"; end; k }
p h.fetch_values(2) { |k: [puts("default")]| k = "x" if k.size > 5; k }
p h.fetch_values(2, 3) { |x, k: [1]| k = "s" if x == 3; [x, k] }
p [5, 6].fetch_values(0, 9) { |i, k: :d| k = i.to_s if i > 5; k }
