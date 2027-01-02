# A last argument of system that is no Hash is converted as before, and runs in the order written
class Word
  def initialize(s) = @s = s
  def to_str
    puts "to_str"
    @s
  end
end
$stdout.sync = true
w = Word.new("x")
p system("test", "x", "=", w)
print "before "
s = "during"
system("echo", s)
puts "after"
p system("echo", w, s)
class Own
  def system(*a) = [:own, a]
  def run(x) = system("echo", x)
  def real(x) = Kernel.system("test", "1", "=", x)
end
p Own.new.run({ chdir: "/" }), Own.new.run("x"), Own.new.real("1")
n = nil
begin
  system("echo", n)
rescue TypeError => e
  puts e.message
end
begin
  system("sh", "-c", "echo a\0b", s)
rescue ArgumentError => e
  puts e.message
end
# a command with nothing in it, and one that is not there, leave a status of their own
def splat(*a) = system(*a)
def spawned(c)
  Process.spawn(c)
rescue SystemCallError => e
  [e.class, e.message]
end
["", "  ", "no_such_command_here"].each do |c|
  system("sh", "-c", "exit 7")
  was = $?.pid
  p splat(c), $?.exitstatus, $?.pid == was
  system("sh", "-c", "exit 7")
  was = $?.pid
  p spawned(c), $?.exitstatus, $?.pid == was
end
