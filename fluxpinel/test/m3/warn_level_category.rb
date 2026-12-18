# warn: levels past the width of an int, a source name that holds ":in ",
# and a category that is checked before the output guard and the uplevel
$stderr = $stdout

def try
  r = yield
  p r
rescue ArgumentError, TypeError, RangeError => e
  puts "#{e.class}: #{e.message}"
end

try { warn("a", uplevel: -1) }
try { warn("b", uplevel: -4294967296) }
try { warn("c", uplevel: 4294967296) }
try { warn("d", uplevel: 2**31 - 1) }
try { warn("e", uplevel: 18446744073709551616) }
eval("warn('f', uplevel: 0)", nil, "part:in name.rb", 7)

try { warn(category: :bogus) }
try { warn(category: 1) }
try { warn("g", category: :bogus) }
try { warn("h", uplevel: -1, category: :deprecated) }
try { warn("i", uplevel: -1, category: :bogus) }
try { warn(uplevel: -1, category: :bogus) }
try { warn(uplevel: "a") }
try { warn("j", uplevel: "a", category: :deprecated) }
$VERBOSE = nil
try { warn("k", category: :bogus) }
try { warn("l", category: 1) }
try { warn("m", uplevel: -1, category: :bogus) }
try { warn("n", uplevel: -1) }
