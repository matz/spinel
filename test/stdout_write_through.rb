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
