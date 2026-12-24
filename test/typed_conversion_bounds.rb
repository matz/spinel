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
