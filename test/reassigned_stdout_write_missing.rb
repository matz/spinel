# An object in $stdout whose class answers write through method_missing: puts,
# print, p, putc and display hand their text to it, as to a write of its own.
class Mm
  attr_reader :log
  def initialize = @log = []
  def method_missing(name, *args)
    return super unless name == :write
    @log << args.map { |a| a.is_a?(String) ? a : [a.class, a] }
    args.sum { |a| a.to_s.bytesize }
  end
  def respond_to_missing?(name, all = false) = name == :write || super
end
class Any
  attr_reader :log
  def initialize = @log = []
  def method_missing(name, *args, &blk) = (@log << [name, args.size, blk.nil?, *args]; 1)
  def respond_to_missing?(*) = true
end
class Sub < Mm
end
class Own < Mm
  def write(*a) = (@log << [:own, *a]; 1)
end
class One
  attr_reader :log
  def initialize = @log = []
  def method_missing(name, text) = (@log << [name, text]; 1)
  def respond_to_missing?(*) = true
end
class None
  def method_missing(name, *args) = name == :other ? 1 : super
  def respond_to_missing?(*) = true
end

def into(o)
  $stdout = o
  yield
rescue NoMethodError, ArgumentError => e
  STDOUT.puts "#{e.class}: #{e.message}"
ensure
  $stdout = STDOUT
end

[Mm.new, Any.new, Sub.new, Own.new].each do |o|
  into(o) { puts "a" }
  into(o) { puts "b\n", [1, [nil]] }
  into(o) { puts }
  into(o) { print "a", 1, :b }
  into(o) { p 1 }
  into(o) { p "x", [2] }
  into(o) { putc "yz" }
  into(o) { 5.display }
  into(o) { $stdout.write("w", 2) }
  o.log.each { |l| p l }
end

o = One.new
into(o) { print "a", "b" }
into(o) { puts "c" }
p o.log
into(None.new) { puts "d" }
into(None.new) { print "d" }
p None.new.other(1.5)

# A method_missing that uses its block, which nothing but the stream calls
class Blk
  attr_reader :log
  def initialize = @log = []
  def method_missing(*args, **opts, &blk) = (@log << [blk.nil?, opts, *args]; 1)
  def respond_to_missing?(*) = true
end
b = Blk.new
$stdout = b
puts "a", 2
printf("%d-%s", 1, "x")
x = ["z", 2][ARGV.size]
r = putc(x)
x.display
$stdout = STDOUT
p r, b.log

# $stderr
class Err
  attr_reader :log
  def initialize = @log = []
  def method_missing(name, *args) = (@log << [name, *args]; 1)
  def respond_to_missing?(*) = true
end
e = Err.new
$stderr = e
warn "w"
$stderr.write("v")
$stderr = STDERR
p e.log

# From a module, a Struct's block, a String subclass
module Miss
  def method_missing(name, *args) = (STDOUT.puts [:mod, name, args].inspect; 1)
  def respond_to_missing?(*) = true
end
class Inc
  include Miss
end
St = Struct.new(:a) do
  def method_missing(name, *args) = (STDOUT.puts [a, name, args].inspect; 1)
  def respond_to_missing?(*) = true
end
class Str < String
  def method_missing(name, *args) = (STDOUT.puts [size, name, args].inspect; 1)
  def respond_to_missing?(*) = true
end
[Inc.new, St.new(4), Str.new("abc")].each do |o|
  $stdout = o
  puts "a"
  print 1
  putc "c"
  $stdout = STDOUT
end

# The stream is chosen before the text is made
class Log
  attr_reader :log
  def initialize = @log = []
  def method_missing(name, *args) = (@log << args; 1)
  def respond_to_missing?(*) = true
end
$first, $second = Log.new, Log.new
class Moves
  def to_s = ($stdout = $second; "c")
  def to_int = ($stdout = $second; 65)
end
$stdout = $first
printf("%s", Moves.new)
$stdout = $first
putc Moves.new
$stdout = STDOUT
p $first.log, $second.log

# An optional parameter before the required ones, and a required keyword
class Opt
  attr_reader :log
  def initialize = @log = []
  def method_missing(kind = :none, name, text) = (@log << [kind, name, text]; 1)
  def respond_to_missing?(*) = true
end
o = Opt.new
into(o) { print "a"; puts "b" }
p o.log
class Key
  def method_missing(name, *args, required:) = 1
  def respond_to_missing?(*) = true
end
class KeyWrite
  def write(*args, required:) = 1
end
into(Key.new) { puts "a" }
into(KeyWrite.new) { puts "a" }
