# In a program with its own write, print or puts, an IO of unknown type was
# left out of the call's dispatch when the arguments held a splat:
# NoMethodError for an instance of IO.
require "tempfile"

class Sink
  def write(x) = $stdout.write("w:#{x}\n")
  def print(x) = $stdout.write("p:#{x}\n")
  def puts(x) = $stdout.write("u:#{x}\n")
end

def w(o, *a) = o.write(*a)
def w1(o, a, *r) = o.write(a, *r)
def wl(o, *r, z) = o.write(*r, z)
def pr(o, *a) = o.print(*a)
def pu(o, *a) = o.puts(*a)
def pu1(o, *a) = o.puts("first", *a)

$stdout.sync = true
s = Sink.new
w(s, "x"); w1(s, "x"); pr(s, "x"); pu(s, "x")

p w($stdout, "a\n")
p w($stdout, "a", 1, :b, "\n")
p w($stdout)
p w1($stdout, "a", "b", "\n")
p wl($stdout, "a", "b", "\n")
p pr($stdout, "a", 2, "\n")
p pu($stdout, "a", ["b", "c"], 3)
p pu($stdout)
p pu1($stdout, "second")

f = Tempfile.new("io_write_splat")
p f.write("hello\n", "there\n")
f.print("x", "y\n")
f.puts("z")
f.close
puts File.read(f.path)
f.unlink

r, wr = IO.pipe
begin
  w(r, "a")
rescue IOError => e
  puts e.message
end
begin
  w(3, "a")
rescue NoMethodError => e
  puts e.message
end
wr.close

# the list is the call's own: a to_s that changes the Array changes no later
# value of it
class Changer
  def initialize(a) = @a = a
  def to_s
    @a[1] = "new"
    "m"
  end
end
def wa(o, a) = o.write(*a)
def pra(o, a) = o.print(*a)
def pua(o, a) = o.puts(*a)
wa(s, ["x"]); pra(s, ["x"]); pua(s, ["x"])
%i[wa pra pua].each do |m|
  a = []
  a << Changer.new(a) << "old" << "\n"
  case m
  when :wa then wa($stdout, a)
  when :pra then pra($stdout, a)
  when :pua then pua($stdout, a)
  end
end

# print ends with $\
def pr2(o, a, b) = o.print(a, b)
begin
  $\ = "!\n"
  pr($stdout, "a", "b")
  pr2($stdout, "a", "b")
ensure
  $\ = nil
end
pr($stdout, "c", "\n")

# an Array inside itself
def pu2(o, a) = o.puts(a)
c = [1]
c << c
pu($stdout, c, 2, c)
pua($stdout, c)
pu2(s, "x")
pu2($stdout, c)
$stdout.puts(c)
