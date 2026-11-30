# A Thread, Fiber or Enumerator block assigns a local of the enclosing
# scope; the enclosing scope and a later block read the new value.
require "tmpdir"

path = File.join(Dir.tmpdir, "sp_thread_block_write_#{Process.pid}.txt")
File.write(path, "line one\nline two\n")

io = nil
Thread.new { io = File.open(path) }.join(5)
p io.class
line = nil
Thread.new { line = io.gets }.join(5)
p line
io.close

st = File.stat(Dir.tmpdir)
Thread.new { st = File.stat(path) }.join(5)
p st.file?
File.delete(path)

err = RuntimeError.new("first")
Thread.new { err = ArgumentError.new("second") }.join(5)
p err.message

sym = :a
Thread.new { sym = :b }.join(5)
p sym

r = (1..3)
Thread.new { r = (4..6) }.join(5)
p r.to_a

fr = (1.0..3.0)
Thread.new { fr = (4.0..5.0) }.join(5)
p fr.first

sr = ("a".."c")
Thread.new { sr = ("x".."z") }.join(5)
p sr.to_a

re = /a+/
Thread.new { re = /b+/ }.join(5)
p re.source

tm = Time.at(0)
Thread.new { tm = Time.at(5) }.join(5)
p tm.to_i

k = String
Thread.new { k = Integer }.join(5)
p k.name

big = 2**70
Thread.new { big = 2**71 }.join(5)
p big

rat = Rational(1, 3)
Thread.new { rat = Rational(2, 3) }.join(5)
p rat

cx = Complex(1, 2)
Thread.new { cx = Complex(3, 4) }.join(5)
p cx

q = Queue.new
Thread.new { q = Queue.new.push(1) }.join(5)
p q.size

md = "abc".match(/b/)
Thread.new { md = "abc".match(/c/) }.join(5)
p md[0]

meth = 1.method(:+)
Thread.new { meth = 5.method(:+) }.join(5)
p meth.call(2)

rnd = Random.new(1)
Thread.new { rnd = Random.new(2) }.join(5)
p rnd.seed

# a Fiber block: the write is visible between resumes
fsym = :a
f = Fiber.new { fsym = :b; Fiber.yield 1; fsym = :c; 2 }
p f.resume, fsym
p f.resume, fsym

fre = /a/
f = Fiber.new { fre = /b/; Fiber.yield 1; fre = /c/; 2 }
p f.resume, fre.source
p f.resume, fre.source

# an Enumerator block
er = (1..2)
e = Enumerator.new { |y| er = (3..4); y << 1; er = (5..6); y << 2 }
p e.next, er.to_a
p e.next, er.to_a

# inside a method
def read_in_thread(path)
  io = nil
  Thread.new { io = File.open(path) }.join(5)
  t = Thread.new { io.gets }
  s = t.value
  io.close
  s
end
File.write(path, "from a method\n")
p read_in_thread(path)
File.delete(path)

def swap_in_thread
  k = String
  t = :a
  Thread.new { k = Symbol; t = :b }.join(5)
  [k.name, t]
end
p swap_in_thread

# the enclosing scope assigns the local after the block is made
late = :before
gate = Queue.new
t = Thread.new { gate.pop; late }
late = :after
gate.push(1)
p t.value

lre = /x/
f = Fiber.new { lre.source }
lre = /y/
p f.resume

# a loop assigns the local again after a block of an earlier round is made
ts = []
lsym = :z
i = 0
while i < 3
  lsym = [:a, :b, :c][i]
  ts << Thread.new { gate.pop; lsym }
  i += 1
end
3.times { gate.push(1) }
p ts.map(&:value)

ts = []
lr = (0..0)
3.times do |n|
  lr = (n..n + 1)
  ts << Thread.new { gate.pop; lr.to_a }
end
3.times { gate.push(1) }
p ts.map(&:value)

# a proc made before the block assigns the local when called after it
pre = /a/
set = proc { pre = /b/ }
t = Thread.new { gate.pop; pre.source }
set.call
gate.push(1)
p t.value

# a retry runs the assignment again
def retry_in_thread
  n = 0
  ts = []
  g = Queue.new
  begin
    sym = n == 0 ? :first : :second
    ts << Thread.new { g.pop; sym }
    n += 1
    raise "again" if n < 2
  rescue
    retry
  end
  2.times { g.push(1) }
  ts.map(&:value)
end
p retry_in_thread

# a parameter assigned after the block is made
def param_in_thread(q)
  g = Queue.new
  t = Thread.new { g.pop; q.pop }
  q = Queue.new
  q.push(:new)
  g.push(1)
  t.value
end
old = Queue.new
old.push(:old)
p param_in_thread(old)

# a rescue binds the local after the block is made
bound = nil
t = Thread.new { gate.pop; bound.class }
begin
  raise "boom"
rescue => bound
end
gate.push(1)
p t.value
