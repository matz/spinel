# puts asks an object of the program's for to_ary first, as CRuby's does: an
# Array answer prints one element per line, nil keeps the object's to_s, and
# any other answer is the TypeError of the conversion.
require "stringio"
class Pair
  def to_ary; ["a", "b"]; end
  def to_s; "pair"; end
end
class Keep
  def to_ary; nil; end
  def to_s; "keep"; end
end
class Bad
  def to_ary; "x"; end
  def to_s; "bad"; end
end
puts Pair.new
puts [Pair.new, "c"]
x = ARGV.empty? ? Pair.new : "s"
puts x
puts Keep.new
sio = StringIO.new
sio.puts Pair.new, Keep.new
p sio.string
STDOUT.puts Pair.new
$stdout.puts Pair.new
begin
  puts Bad.new
rescue TypeError => e
  puts e.class
end
