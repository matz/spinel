# A bare puts while $stdout holds an object of the program's whose class has
# a write asks each argument for to_ary first, as CRuby's does: an Array
# answer prints one element per line through the write, nil keeps the
# object's to_s, and any other answer is the TypeError of the conversion.
# print hands the write each argument itself, as CRuby's does.
class Sink
  attr_reader :calls
  def initialize; @calls = []; end
  def write(*a); @calls << a.map { |x| x.is_a?(String) ? x.dup : x }; a.size; end
end
class Sink1
  attr_reader :calls
  def initialize; @calls = []; end
  def write(s); @calls << (s.is_a?(String) ? s.dup : s); 1; end
end
class Pair
  def to_ary; ["a", "b"]; end
  def to_s; "pair"; end
  def inspect; "#<Pair>"; end
end
class Keep
  def to_ary; nil; end
  def to_s; "keep"; end
end
class Bad
  def to_ary; "x"; end
  def to_s; "bad"; end
end
saved = $stdout
[Sink.new, Sink1.new].each do |sink|
  $stdout = sink
  puts Pair.new
  puts [Pair.new, "c", [Keep.new]]
  puts Keep.new
  x = ARGV.empty? ? Pair.new : "s"
  puts x
  print Pair.new, "\n"
  begin
    puts Bad.new
  rescue TypeError => e
    $stdout = saved
    puts e.class
  end
  $stdout = saved
  p sink.calls
end
