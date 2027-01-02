# The options of spawn and its environment may be an object of a class below Hash
class Opts < Hash
end
class More < Opts
  def initialize(dir)
    super()
    self[:chdir] = dir
  end
end
def wait(pid)
  Process.wait(pid)
  p $?.exitstatus
end
o = Opts.new
o[:chdir] = "/"
wait spawn("sh", "-c", 'test "$PWD" = / && exit 5', o)
wait spawn("sh", "-c", 'test "$PWD" = / && exit 6', More.new("/"))
wait Process.spawn('test "$PWD" = / && exit 7', o)
e = Opts.new
e["SPAWN_SUB"] = "x"
wait spawn(e, "sh", "-c", 'test "$SPAWN_SUB" = x && exit 8')
wait spawn(e, "sh", "-c", 'test "$SPAWN_SUB$PWD" = x/ && exit 9', o)
a = ["-c", 'test "$PWD" = / && exit 10']
wait spawn("sh", *a, o)
wait spawn("sh", "-c", "exit 11", Opts.new)
[o, More.new("/")].each { |h| wait spawn("sh", "-c", 'test "$PWD" = / && exit 12', h) }
b = Opts.new
b[:bogus] = 1
begin
  spawn("sh", "-c", "exit 0", b)
rescue ArgumentError => x
  puts x.message
end
p o, e
