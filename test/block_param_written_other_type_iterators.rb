# A block parameter that never-run code sets to a value of another type,
# bound by map.with_index / each.with_index and by a Hash's select.
p [1, 2, 3].map.with_index { |x, i| i = nil if ARGV.size > 99; x * i }
p (1..3).map.with_index { |x, i| i = nil if ARGV.size > 99; x * i }
p [1, 2].each.with_index { |x, i| i = nil if ARGV.size > 99; p x * i }
p [5, 6].map.with_index(1) { |x, i| i = nil if ARGV.size > 99; x * i }
ENV["SPINEL_TEST_BPW"] = "1"
p ENV.select { |k, _| _ = 1 if ARGV.size > 99; k == "SPINEL_TEST_BPW" }
p ENV.reject { |k, _| _ = 1 if ARGV.size > 99; k != "SPINEL_TEST_BPW" }
p ENV.map { |k, _| _ = 1 if ARGV.size > 99; k }.include?("SPINEL_TEST_BPW")
h = { "a" => "x", "b" => "y" }
p h.select { |k, v| v = 1 if ARGV.size > 99; k == "a" }
p h.map { |k, v| v = 2 if ARGV.size > 99; [k, v] }
