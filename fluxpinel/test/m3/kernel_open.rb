# Kernel#open: a path, a block, the to_open of the argument, and its errors
path = "/tmp/fluxpinel_kernel_open_#{$$}"
p open(path, "w") { |f| f.write("abc\n") }
p open(path).read, open(path) { |f| [f.class, f.gets] }, open(path, mode: "r", &:read)
p Kernel.open(path, &:read), Object.new.send(:open, path, &:read), Kernel.open(path).gets
r = open(path) { |f| break f }
p r.closed?
def size(path) = open(path) { |f| return f.read.size }
p size(path)
File.delete(path)
o = Object.new
def o.to_open(*a, **k) = [:to_open, a, k]
p open(o, "r", x: 1), open(o) { |v| [:block, v] }
begin; open("/nonexistent/x"); rescue => e; p e.class, e.message; end
begin; open(3.5); rescue => e; p e.class, e.message; end
begin; open(3); rescue => e; p e.class, e.message; end
begin; open; rescue => e; p e.class, e.message; end
begin; "".open("x"); rescue => e; p e.class, e.message; end
class Mine
  def open(*a) = [:mine, a]
  def call = open("q")
end
p Mine.new.call
