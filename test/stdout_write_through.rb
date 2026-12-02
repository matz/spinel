# A bare puts or print while $stdout holds an object whose class has a write
# but no puts or print: Kernel#puts and Kernel#print write each line, or each
# argument, through that write, as CRuby does. A writer taking one argument
# gets the line and its newline as two calls; one taking several gets both
# in one.
class Sink1
  attr_reader :calls
  def initialize; @calls = []; end
  def write(s); @calls << (s.is_a?(String) ? s.dup : s); 1; end
end
class SinkN
  attr_reader :calls
  def initialize; @calls = []; end
  def write(*s); @calls << s.map { |x| x.is_a?(String) ? x.dup : x }; 1; end
end
class Loud
  attr_reader :calls
  def initialize; @calls = []; end
  def write(*s); @calls << [:write, *s]; 1; end
  def puts(*a); @calls << [:puts, *a]; nil; end
end
def report
  r1 = puts "a", ["b", ["c"]], nil, 7, "d\n", :e
  r2 = puts
  r3 = print "x", 1, nil
  [r1, r2, r3]
end
[Sink1.new, SinkN.new, Loud.new].each do |sink|
  saved = $stdout
  $stdout = sink
  rs = report
  $stdout = saved
  p sink.calls
  p rs
end
p report

# An Array holding itself prints CRuby's one `[...]` line; a to_s with a NUL
# byte keeps every byte; the arguments are all read before the first write.
class Odd
  def to_s; "a\0b"; end
end
class Tail
  attr_reader :calls
  def initialize; @calls = []; end
  def write(s); @calls << s.dup; $tail = "new"; 1; end
end
$tail = "old"
sink = Tail.new
saved = $stdout
$stdout = sink
a = []
a << a
puts a, Odd.new
$tail = "old"
puts "first", $tail
$stdout = saved
p sink.calls

# A write that cannot take the line and its newline raises CRuby's
# ArgumentError; an Array subclass with a write takes them.
class Narrow
  def write(s = ""); 1; end
end
saved = $stdout
$stdout = Narrow.new
begin
  puts "a"
rescue ArgumentError => e
  saved.puts "ArgumentError: #{e.message}"
end
$stdout = saved
class Lines < Array
  def write(s); self << s.dup; 1; end
end
lines = Lines.new
$stdout = lines
puts "a"
print "b"
$stdout = saved
p lines

# A write taking only a keyword cannot take the line: CRuby's ArgumentError.
class Keyed
  def write(k:); 1; end
end
saved = $stdout
$stdout = Keyed.new
begin
  puts "a"
rescue ArgumentError => e
  saved.puts "ArgumentError: #{e.message}"
end
$stdout = saved

# A write that empties the Array being written stops the walk there.
class Clearing
  attr_reader :calls
  def initialize(arr); @arr = arr; @calls = []; end
  def write(s); @calls << s.dup; @arr.clear; 1; end
end
arr = ["a", "b"]
sink = Clearing.new(arr)
saved = $stdout
$stdout = sink
puts arr
$stdout = saved
p sink.calls
