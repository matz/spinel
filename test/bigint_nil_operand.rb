# spinel: int64
# A value typed Bignum that is nil answers and raises as nil does. A method
# whose returns come in the order Integer, nil, Bignum is typed Bignum, with
# nil its NULL: nil.abs answered 0, nil.is_a?(Integer) true, and nil == 0
# raised.
def pick(n)
  return 1 if n == 1
  return nil if n == 0
  2 ** 70
end

def try(label)
  puts "#{label}: #{yield.inspect}"
rescue NoMethodError, TypeError, ArgumentError => e
  puts "#{label}: #{e.class}: #{e.message}"
end

[0, 1, 2].each do |n|
  v = pick(n)
  puts "-- #{n}"
  try("==") { [v == 0, v != 0, 1 == v, v == nil, nil == v, 2 ** 70 == v] }
  try("eql?") { [v.eql?(1), v.equal?(nil), v === nil, Integer === v] }
  try("is_a?") { [v.is_a?(Integer), v.is_a?(NilClass), v.nil?, v.respond_to?(:abs)] }
  try("<=>") { [v <=> 1, 1 <=> v, v <=> v] }
  try("to_i") { [v.to_i, v.to_s, v.inspect] }
  try("+") { v + 1 }
  try("rhs +") { 1 + v }
  try("rhs big *") { 2 ** 70 * v }
  try("rhs float") { 2.5 + v }
  try("<") { v < 5 }
  try("rhs <") { 1 < v }
  try("-@") { -v }
  try("~") { ~v }
  try("<<") { v << 1 }
  try(">>") { v >> 1 }
  try("abs") { v.abs }
  try("even?") { v.even? }
  try("floor") { v.floor }
  try("size") { v.bit_length }
  try("integer?") { v.integer? }
  try("coerce") { v.coerce(1) }
  try("[]") { v[0] }
end
try("index") { [1, 2][pick(0)] }
try("to_s(2)") { pick(0).to_s(2) }

# The same value from each kind of slot.
class Slots
  @@c = 1
  def initialize(n)
    @i = 1
    @i = nil if n == 0
    @i = 2 ** 70 if n == 2
    @@c = nil if n == 0
    @@c = 2 ** 70 if n == 2
  end
  def answers = [@i.is_a?(Integer), @@c.is_a?(Integer), @i == 1, @@c == 1]
end
p Slots.new(0).answers, Slots.new(2).answers

from_lambda = ->(n) { return 1 if n == 1; return nil if n == 0; 2 ** 70 }
p from_lambda.call(0).nil?, from_lambda.call(0).is_a?(Integer), from_lambda.call(2)

$g = 1
$g = nil if ARGV.empty?
$g = 2 ** 70 if ARGV.size == 3
p $g.is_a?(Integer), $g == 1

def rescued(n)
  raise "none" if n == 0
  n == 1 ? 1 : 2 ** 70
rescue RuntimeError
  nil
end
p rescued(0) == 0, rescued(2) == 2 ** 70

# The operands run once, the receiver first.
def note(tag, v)
  puts tag
  v
end
try("order") { note("left", 2 ** 70) + note("right", pick(0)) }
def rebound(n)
  i = 3
  i + (i = 10; pick(n))
end
try("rebound") { [rebound(1), rebound(2)] }
try("rebound nil") { rebound(0) }

# A nil receiver raises after its arguments have run.
try("args first") { pick(0) + note("argument", 1) }
try("args raise") { pick(0) << Integer("x") }
try("lambda arg") { note("left", 1) + from_lambda.call(note("right", 0)) }
try("lambda arg") { note("left", 1) + from_lambda.call(note("right", 2)) }

# An argument that raises comes before the error for the nil receiver, whether or not it has a side effect.
zero = ARGV.size
begin
  pick(0) + (1 / zero)
rescue ZeroDivisionError, NoMethodError => e
  puts e.class
end
begin
  pick(0).pow(note("first", 2), 1 / zero)
rescue ZeroDivisionError, NoMethodError => e
  puts e.class
end

# Each level evaluates its argument once, in the program and in the C.
p pick(2) + (pick(2) + (pick(2) + (pick(2) + (pick(2) + (pick(2) + (pick(2) + (pick(2) + note("leaf", 1))))))))

# A nil Bignum compared with a Float.
p((pick(0) <=> 1.0), (1.0 <=> pick(0)), (pick(2) <=> 1.0), (1.0 <=> pick(2)))
p((from_lambda.call(0) <=> 1.0), (1.0 <=> from_lambda.call(0)), (from_lambda.call(2) <=> 1.0))
