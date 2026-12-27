# A boxed value answers a builtin method no arm of the boxed dispatch serves
# as a receiver of its own class does: with a block the method leaves unused,
# with an operand it refuses, and through a nil or a wrong class beside it.
def try
  r = yield
  p r
rescue StandardError => e
  puts "#{e.class}: #{e.message}"
end

t = Time.at(0, 5, :nsec).utc
vals = [t, 7, "ab", 3.5, 2r, 1i, /a(b)?/, (1..3), {"a" => 1}, [1, 2], :sym]

time = vals[0]
try { time.year { 1 } }
try { time.monday? { 1 } }
try { time.nsec { 1 } }
try { time.utc_offset { 1 } }

int = vals[1]
try { int.floor(:a) { 1 } }
try { int.allbits?(3) { 1 } }
try { int.pow(2) { 1 } }

str = vals[2]
try { str.crypt("ab") { 1 } }
try { str.dedup { 1 } }

re = vals[6]
try { re.source { 1 } }
try { re.names { 1 } }
try { re.options { 1 } }

hash = vals[8]
try { hash.to_hash { 1 } }
try { hash.to_hash { 1 }.equal?(hash) }
ary = vals[9]
try { ary.union([3]) { 1 } }
try { ary.intersection([2]) { 1 } }

# the value of another class still has no such method
wrong = vals[10]
try { wrong.year { 1 } }
try { wrong.union([3]) { 1 } }

# a nil beside the value
maybe = vals.size > 3 ? t : nil
try { maybe.yday { 1 } }
none = vals.size > 99 ? t : nil
try { none.yday { 1 } }

# the answer is a value like any other
year = time.year { 1 }
p year + 1

# An arm that converts where the call's plan names no conversion is dropped, not left calling a method nothing keeps.
class OnlyToInt; def to_int = 5; end
count = OnlyToInt.new
[7, "s"].each { |v| puts((v.pow(count) { 1 } rescue $!.class)) if v == "s" }
[7, "s"].each { |v| puts((v.gcd(count) { 1 } rescue $!.class)) if v == "s" }

# A Range's arm walks it as an Array, so an Array method of the program's own has no arm there.
module OwnSlices; def slice_when(*a, &b) = [:own, super(*a, &b)]; end
class Array; prepend OwnSlices; end
[[1, 2], 1..3, "s"].each { |v| puts((v.slice_when rescue $!.class)) if v == "s" }
