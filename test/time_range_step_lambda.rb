a = Time.utc(2026, 1, 1, 2)
b = Time.utc(2026, 1, 1)
(a..b).step(-3600) { |t| puts ->(x) { x.hour }.call(t) }
(b...a).step(1800) { |t| puts ->(x) { x.min }.call(t) }
(b..a).step(3600) { |t| puts t.hour }
(1..3).step(2) { |n| puts ->(x) { x + 1 }.call(n) }
