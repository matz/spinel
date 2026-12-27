# File.new and File.open of a descriptor, path: and IO.sysopen
require "tempfile"
f = File.new(IO.sysopen(__FILE__))
p f.class, f.path, f.gets
f.close
io = IO.new(IO.sysopen(__FILE__, "r"), "r")
p io.class, io.gets.size
io.close
File.open(__FILE__) do |g|
  h = File.new(g.fileno, "r", path: "x/y", autoclose: false)
  p h.path, h.gets, h.class
  p File.open(g.fileno, path: "z", autoclose: false) { |k| [k.path, k.class] }
  h.close
  p g.closed?, g.pos.class
end
p((File.new(9999, "r") rescue $!.class))
p((IO.sysopen("/no/such/file") rescue $!.class))
path = File.join(Dir.tmpdir, "fx-sysopen-#{Process.pid}")
w = IO.for_fd(IO.sysopen(path, File::WRONLY | File::CREAT, 0600), "w")
w.write("abc")
w.close
p File.read(path), File.stat(path).mode.to_s(8)
File.unlink(path)
t = Tempfile.create(anonymous: true)
t.write("anonymous")
t.rewind
p t.class, t.path.end_with?("/"), t.read
t.close
# the text of a File with a descriptor and no path, and an empty path
File.open(__FILE__) do |g|
  fd = g.fileno
  a = File.new(fd, autoclose: false)
  b = File.new(fd, autoclose: false, path: "")
  c = File.new(fd, autoclose: false, path: "x/y")
  d = IO.new(fd, autoclose: false)
  [a, b, c, d].each do |x|
    puts x.inspect.sub(/\d+/, "N")
    p x.path if x.is_a?(File)
    x.close
    puts x.inspect
  end
end
