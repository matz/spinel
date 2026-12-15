# spinel: int64
big = 9223372036854775807

def try
  yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

ints = [1, 2, 3].freeze
floats = [1.5, 2.5, 3.5].freeze
strs = %w[a b c].freeze
mixed = [1, "b", :c].freeze

try { ints.slice!(1, big) }
try { ints.slice!(1, 2) }
try { floats.slice!(1, big) }
try { strs.slice!(1, big) }
try { mixed.slice!(1, big) }
try { [ints, floats, strs, mixed].each { |a| a.slice!(0, big) } }
box = [ints, "str", floats].first
try { box.slice!(1, big) }

try { [1, 2, 3].slice!(1, big) }
try { [1.5, 2.5].slice!(1, big) }
try { %w[a b].slice!(1, big) }
try { [1, "b"].slice!(1, big) }
