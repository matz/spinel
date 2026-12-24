# $LOAD_PATH is one list for the script and for the kernel: each sees what the
# other changed, and the kernel an object by its to_path
require "pathname"
k = FxKernel::Paths.new
n = $LOAD_PATH.size
$LOAD_PATH << "/nodir/a"
p k.has?("/nodir/a")
$LOAD_PATH.unshift(Pathname.new("/nodir/b"))
p k.list.first, k.has?("/nodir/a"), $LOAD_PATH.first.class
k.push("/nodir/c")
p $LOAD_PATH.last, $LOAD_PATH.first.class, $LOAD_PATH.size - n
$LOAD_PATH.delete("/nodir/a")
p k.has?("/nodir/a"), k.list.last
$LOAD_PATH << "/nodir/d"
k.drop("/nodir/d")
p $LOAD_PATH.include?("/nodir/a"), $LOAD_PATH.last, $LOAD_PATH.size - n
$LOAD_PATH << 5
begin
  k.list
rescue TypeError => e
  puts e.message
end
$LOAD_PATH.pop
p k.list.last

# a list that compiled code holds is one with the script's
$LOAD_PATH << "/nodir/e"
p k.held(-> { $LOAD_PATH << "/nodir/f" })
p k.held(-> { $LOAD_PATH.unshift("/nodir/g"); $LOAD_PATH.pop })
p k.held_eval('$LOAD_PATH.delete("/nodir/f")'), k.list.first, $LOAD_PATH.last
# compiled code that reorders the directories keeps the objects
$LOAD_PATH << Pathname.new("/nodir/p") << Pathname.new("/nodir/q")
k.reverse
p $LOAD_PATH.first(2), $LOAD_PATH.first.class
k.reverse
p $LOAD_PATH.last(2)
$LOAD_PATH.pop(2)
# a list that the script keeps in a variable
kept = $LOAD_PATH
saved = kept.dup
kept.replace(["/nodir/1", "/nodir/2", "/nodir/3"])
k.reverse
p kept.first, [0] + kept
k.reverse
p [*kept]
k.push("/nodir/4")
kept.sort! { |a, b| b <=> a }
p k.list, kept.size
kept[0] = "/nodir/5"
p k.list
# ...and changes in a block that runs compiled code
kept.map! { |d| k.list; d + "x" }
p k.list
begin
  kept.map! { |d| k.list; d.end_with?("3x") ? raise("stop") : d + "y" }
rescue => e
  p e.message, k.list
end
kept.delete_if { |d| k.list; d.end_with?("y") }
p k.list
# the kernel reorders a list that it kept, and the script reads its own with no method call
def args(*a) = a
own = +"/nodir/own"
kept.replace([own, "/nodir/2", Pathname.new("/nodir/3")])
k.hold
k.kept_list
k.kept_reverse
x, = kept
p x
k.kept_reverse
p [*kept]
k.kept_reverse
p args(*kept)
k.kept_reverse
p "#{kept}", [kept, []].flatten.size
k.kept_reverse
case kept
in [x, *] then p x
end
k.kept_change
x, = kept
p x
# a String of the list that either side changes in place is one String
kept.replace([own, "/nodir/2"])
p k.kept_list
own << "_a"
p k.kept_list, k.list
own.setbyte(7, 79)
p k.kept_list
own.replace("/nodir/other")
p k.list
k.kept_append
p own, kept.first.equal?(own)
kept.replace(saved)
kept.replace(saved)
# a compiled to_path that adds a directory while a require asks it
require "tmpdir"
Dir.mktmpdir do |d|
  Dir.mkdir("#{d}/a")
  Dir.mkdir("#{d}/b")
  File.write("#{d}/a/lp_held_a.rb", "")
  File.write("#{d}/b/lp_held_b.rb", "")
  $LOAD_PATH.unshift(FxKernel::AddingDir.new("#{d}/a", "#{d}/b"))
  p require("lp_held_a"), require("lp_held_b"), $LOAD_PATH.first.class
  $LOAD_PATH.shift
  $LOAD_PATH.pop
end

# an object twice in the list is converted once for each place
class Turns
  def initialize = @n = 0
  def to_path = "/nodir/turn#{@n += 1}"
end
turns = Turns.new
$LOAD_PATH.replace(["/nodir/base", turns, turns])
p k.list

# a to_path that stops in one Fiber or Thread: a read of another one converts too
class Waits
  def initialize(&wait) = @wait = wait
  def to_path = (@wait.call; "/nodir/waited")
end
main = Fiber.current
$LOAD_PATH.replace([Waits.new { Fiber.yield :waiting if Fiber.current != main }])
reader = Fiber.new { k.list }
p reader.resume, k.list
first = true
$LOAD_PATH.replace([Waits.new { was, first = first, false; sleep 0.3 if was }])
reader = Thread.new { k.list }
sleep 0.1
p k.list, reader.value

# a == that reads and writes the list from compiled code while delete runs
class Needle
  def initialize(k) = (@k, @n = k, 0)
  def to_str = "drop"
  def ==(o)
    @n += 1
    @k.has?("x") if @n == 2
    @k.list if @n == 3
    @k.mark if @n == 4
    o == "drop"
  end
end
$LOAD_PATH.replace(%w[a drop b drop c d])
$LOAD_PATH.delete(Needle.new(k))
p $LOAD_PATH, k.list

# an Enumerator writes into the list with no method call on it
$LOAD_PATH.replace(%w[a b c])
$LOAD_PATH.map!.with_index { |d, i| k.list; "#{d}#{i}" }
p k.list
e = $LOAD_PATH.to_enum(:map!)
e.each { |d| k.list; "#{d}t" }
p k.list
$LOAD_PATH.replace(saved)
