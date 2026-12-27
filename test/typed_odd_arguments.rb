# Typed receivers given an argument of an unexpected kind: an object with
# no #coerce to a number's division family or to an Integer's upto and
# downto, a Float or a Bignum searched for in an Integer Array, a plain
# Object as a shift count, a Bignum to zip, a Symbol to a Symbol's String
# methods, and a bound of another class to Time#between? and #clamp.
class ToStr; def to_str = "ab"; end
class ToInt; def to_int = 2; end

def try
  r = yield
  puts r.inspect
rescue => e
  puts "#{e.class}: #{e.message}"
end

x = 12
f = 2.5
try { x.div(ToInt.new) }
try { x.modulo(ToStr.new) }
try { x.divmod(ToInt.new) }
try { x.pow(ToInt.new) }
try { x.ceildiv(ToInt.new) }
try { x.remainder(Object.new) }
try { f.divmod(ToInt.new) }
try { f.div(ToStr.new) }
try { f.quo(Object.new) }
try { x.upto(ToInt.new) { |i| p i } }
try { x.downto(ToStr.new) { |i| p i } }

a = [1, 2, 1]
w = 1.5
try { a.count(1.5) }
try { a.count(1.0) }
try { a.include?(w) }
try { a.include?(2.0) }
try { a.index(1.5) }
try { a.index(2.0) }
try { a.rindex(1.0) }
try { a.find_index(w) }
try { a.include?(2**70) }
try { a.any?(1.5) }
try { a.none?(1.5) }
try { a.one?(2.0) }
try { a.dup.delete(1.5) }
try { a.dup.delete(2r) }
try { (1..6).count(1.5) }
try { (1..6).find_index(1.5) }

try { x >> Object.new }
try { x << Object.new }
try { x >> ToInt.new }
try { [1, 2].zip(2**70) }
try { (1..2).zip(2**70) }

s = :abc
try { s.start_with?(:a) }
try { s.end_with?(:c) }
try { s.match(:a) }
try { s.match?(:a) }
try { s[:a] }
try { s.start_with?("a") }
try { s <=> :abd }

t = Time.utc(2024)
try { t.between?(Time.utc(2020), nil) }
try { t.between?("s", Time.utc(2025)) }
try { t.between?(:s, Time.utc(2025)) }
try { t.clamp(nil, Time.utc(2021)) }
try { t.clamp(1.5, Time.utc(2021)) }
try { t.clamp(Time.utc(2020), 3) }
try { t.between?(Time.utc(2020), Time.utc(2025)) }
