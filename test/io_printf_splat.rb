# printf on an IO with a splat among its arguments: the list's first value
# is the format and the rest are its arguments, as for Kernel#printf. On a
# receiver known to be an IO the generated C passed the Array where the
# format goes and did not compile; on one that may also be an object of the
# program's own class with a printf, the IO raised NoMethodError.

def out(io, *args) = io.printf(*args)
out($stdout, "%d-%s\n", 3, "z")
out($stdout, "%05.1f|%-3s|%x\n", 3.14159, "a", 255)
out(STDOUT, "plain\n")

list = ["%s and %s\n", :a, [1, 2]]
$stdout.printf(*list)
$stdout.printf("%s/%s\n", *[7, 8])
$stdout.printf("%s|%s|%s\n", 1, *[2], 3)

begin
  $stdout.printf(*[])
rescue ArgumentError => e
  puts "empty: #{e.message}"
end
begin
  $stdout.printf(*["%s %s\n", 1])
rescue ArgumentError => e
  puts "short: #{e.message}"
end

# beside a class of the program's own that defines printf
class Log
  attr_reader :lines

  def initialize = @lines = []
  def printf(fmt, *a) = @lines << format(fmt, *a)
end

def emit(io, *args) = io.printf(*args)
log = Log.new
emit(log, "%d+%d", 1, 2)
emit($stdout, "%d*%d=%d\n", 3, 4, 12)
emit(log, "%s", "x")
p log.lines
begin
  emit($stdout)
rescue ArgumentError => e
  puts "empty: #{e.message}"
end
# a File::Stat has no printf, an empty list's or another
[[], ["%s", "y"]].each do |a|
  emit(File.stat("."), *a)
rescue NoMethodError
  puts "stat: NoMethodError"
end

# a to_s that changes the splatted Array: the call formats what it was given
class Grow
  def initialize(list) = @list = list
  def to_s = (@list << "late"; "grow")
end
args = ["%s %s\n"]
args << Grow.new(args) << "end"
emit($stdout, *args)
p args.size
