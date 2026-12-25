# A String's clamp with a bound of the program's own class compares at run
# time, the class predicates given a value that is no Class raise CRuby's
# TypeError, and a program's #to_int serves the Integer slots no call names
# (with_index's offset, step's stride) while an Integer's step to an object
# with no #coerce fails its comparison.
class ToStr; def to_str = "ab"; end
class ToInt; def to_int = 2; end

def try
  r = yield
  puts r.inspect.sub(/0x\h+/, "X")
rescue => e
  puts "#{e.class}: #{e.message}"
end

x = "hello"
try { x.clamp(ToStr.new, "z") }
try { x.clamp("a", ToStr.new) }
try { "c".clamp(ToStr.new, "z") }
try { x.clamp("a", "z") }

try { 1.is_a?(5) }
try { "s".kind_of?(nil) }
try { [1].instance_of?("x") }
try { 1.is_a?(Integer) }

try { [5, 6].each.with_index(ToInt.new).to_a }
try { 12.step(20, ToInt.new) { |i| print i, " " } }
try { 12.step(ToInt.new) { } }
try { 12.upto(ToInt.new) { } }

# clamp with one argument that is no Range, Integer#fdiv and #digits given
# an object, and byteindex given a needle that is no String
class V
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = v <=> o.v
end
try { 12.clamp(nil) }
try { 12.clamp(3) }
try { 12.clamp(:s) }
try { 2.5.clamp("s") }
try { V.new(1).clamp(nil) }
try { 12.clamp(3..5) }
try { 12.fdiv(ToInt.new) }
try { 12.fdiv(4) }
try { 12.digits(ToInt.new) }
try { 12.digits(Object.new) }
s = "hello"
try { s.byteindex(nil) }
try { s.byteindex(3) }
try { s.byterindex(:l) }
try { s.byteindex(ToStr.new) }
try { s.byteindex("l") }

# a pattern that is an object: its to_str gives the source, and one with
# none is named in the TypeError
class NoStr; end
try { s.match(ToStr.new) }
try { s.match?(ToStr.new) }
try { s.match(ToInt.new) }
try { s.match?(NoStr.new) }
try { s.sub(NoStr.new, "a") }
try { s.gsub(NoStr.new, "a") }
try { s.split(NoStr.new) }
try { s.partition(NoStr.new) }
try { s.scan(NoStr.new) }
