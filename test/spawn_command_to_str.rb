# spawn, exec, IO.popen and Open3 convert the command and its arguments
# through to_str, in order, before they open or start anything.
require "open3"

class Word
  def initialize(text, name = nil)
    @text = text
    @name = name
  end

  def to_str
    puts "asked #{@name}" if @name
    @text
  end
end
class Wrong
  def to_str = 5
end
class Stop
  def to_str = raise(ArgumentError, "stop")
end
$stdout.sync = true

Process.wait(spawn(Word.new("echo line")))
Process.wait(spawn("echo", Word.new("one", :first), Word.new("two words", :second)))
Process.wait(Process.spawn([Word.new("echo"), Word.new("name")], "pair"))
Process.wait(spawn({ "V" => "v" }, [Word.new("echo $V"), 1][0]))
Process.wait(spawn(*[Word.new("echo"), Word.new("splat")]))
pid = fork { exec(Word.new("echo"), Word.new("exec")) }
Process.wait(pid)

p IO.popen(Word.new("echo popen")).read
p IO.popen(["echo", Word.new("list")]).read
p Open3.capture2(Word.new("echo capture"))[0]
p Open3.capture3("echo", Word.new("three"))[0]
Open3.popen2(Word.new("cat")) do |i, o, _|
  i.print "through"
  i.close
  p o.read
end

# The pair is held before either of its two converts.
pair = [nil, Word.new("kept")]
shift = Object.new
shift.define_singleton_method(:to_str) { pair[1] = Word.new("lost"); "echo" }
pair[0] = shift
Process.wait(spawn(pair, "held"))

[Object.new, Wrong.new, Stop.new, 5, nil, :echo, "ec\0ho", ["echo"]].each do |bad|
  spawn(bad, out: "/dev/null")
rescue => e
  puts "#{e.class}: #{e.message}"
end
begin
  spawn("echo", Word.new("x", :before), Wrong.new, Word.new("y", :after))
rescue TypeError => e
  puts e.message
end

# to_ary is asked before to_str, and a list of one converts its name once.
class Both
  def to_str = "echo"
  def to_ary = [Word.new("echo", :pair), "zero"]
end
Process.wait(spawn(Both.new, "both"))
p IO.popen([Both.new], &:read)
p IO.popen(Both.new, &:read)
begin
  IO.popen([Word.new("echo a | tr a b", :one)], &:read)
rescue Errno::ENOENT => e
  puts e.message
end
