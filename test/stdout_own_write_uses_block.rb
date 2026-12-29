# The write of an object in $stdout that takes or asks for a block: puts, print, p and putc call it with none
class Rest
  attr_reader :log
  def initialize = @log = []
  def write(*a, &b)
    @log << [b.nil?, *a]
    a.size
  end
end
class One
  attr_reader :log
  def initialize = @log = []
  def write(s, &b)
    @log << (b ? b.call(s) : s)
    1
  end
end
class Asks
  attr_reader :log
  def initialize = @log = []
  def write(s)
    @log << [block_given?, s]
    yield s if block_given?
    1
  end
end
class Opt
  attr_reader :log
  def initialize = @log = []
  def write(s, t = :none, &b)
    @log << [s, t, b]
    1
  end
end
class Sub < One
end
module Writes
  def write(*a, &b) = (@log << [:mod, b.nil?, *a]; 1)
end
class Mixed
  include Writes
  attr_reader :log
  def initialize = @log = []
end
def out(o)
  $stdout = o
  puts "a"
  puts 1, [2, nil]
  print "b", 3
  p :c
  putc 65
  $stdout.write("d")
ensure
  $stdout = STDOUT
end
[Rest.new, One.new, Asks.new, Opt.new, Sub.new, Mixed.new].each do |o|
  out(o)
  p o.class, o.log
end
# the program's own call still gives a block
o = One.new
o.write("x") { |s| s * 2 }
a = Asks.new
a.write("y") { |s| p s }
p o.log, a.log
# $stderr's own write
e = Rest.new
$stderr = e
$stderr.write("w")
warn "careful"
$stderr = STDERR
p e.log
# a write made again takes the lines from there on
class Again
  attr_reader :log
  def initialize = @log = []
  def write(s, &b) = (@log << [1, b.nil?, s]; 1)
end
g = Again.new
$stdout = g
puts "a"
class Again
  def write(*a, &b) = (@log << [2, b.nil?, *a]; 1)
end
puts "b"
$stdout = STDOUT
p g.log
# through super, the block handed on
class Up < One
  def write(*a, &b) = a.sum { |x| super(x.to_s.upcase, &b) }
end
u = Up.new
$stdout = u
puts "x", :y
print "z", nil
$stdout = STDOUT
p u.log
