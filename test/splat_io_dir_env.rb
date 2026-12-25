# A splat and Kernel#Array convert a File or an IO to its lines, a Dir to its names and ENV to its pairs.
require "tmpdir"
PATH = File.join(Dir.tmpdir, "spinel_splat_io_#{Process.pid}")
DIR = PATH + "_d"
File.write(PATH, "a\nb\n")
Dir.mkdir(DIR)
def m(*a) = p(a)
def y = yield(*File.open(PATH))
def maybe(f) = f ? File.open(PATH) : nil
y { |a, b| p a, b }
p [*maybe(true)], [*maybe(false)]
m(*maybe(false))
io = File.open(PATH)
io.gets
p [*io], [*io]
v = [Dir.new(DIR), ENV, File.open(PATH), 3]
p [*v[0]].sort, Array(v[0]).sort, v[0].to_a.sort
p [*v[1]].size == ENV.size, Array(v[1]).size == ENV.size, Array(ENV).size == ENV.size
m(*v[2])
p [*v[3]], Array(v[3])
r, w = IO.pipe
w << "x\ny"; w.close
m(0, *r)
p Array(Dir.new(DIR)).sort
s = File.stat(PATH)
p [*s].size, Array(s).size
class Lines
  def initialize(*l) = @l = l
  def l = @l
end
p Lines.new(*File.open(PATH)).l
pr = ->(*q) { p q }
pr.(*File.open(PATH))
case "b\n" when "q", *v[2] then p :hit else p :miss end
f = File.open(PATH); f.close
begin; p [*f]; rescue IOError => e; p e.message; end
begin; p Array(f); rescue IOError => e; p e.message; end
p [1].push(*File.open(PATH))
puts(*File.open(PATH))
p "%s|%s" % [*File.open(PATH)]
a, *b = *File.open(PATH)
p a, b
x = *File.open(PATH)
p x
def no_dir(f) = f ? Dir.new(DIR) : nil
p [*no_dir(true)].sort, [*no_dir(false)], Array(no_dir(false))
e = [*ENV]
p e[0].class, e.size == ENV.size
File.delete(PATH)
Dir.rmdir(DIR)
