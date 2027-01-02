# define_singleton_method with a Proc value runs the Proc, wherever the call
# stands: on main, on an object, in a branch, a block, a loop or a method, and
# as a value. Two objects made by one call keep a Proc each.
h = {one: proc { 1 }, me: proc { |n = 0, k: 2, &b| [self.class, n, k, b&.call] }}
define_singleton_method(:one, &h[:one])
p one
self.define_singleton_method(:me, &h[:me])
p me, me(1, k: 3) { 4 }

class Box
  def initialize(v) = @v = v
  def get = :class
end
o = Box.new(7)
@pr = proc { |x| [@v, x] }
o.define_singleton_method(:with, &@pr)
p o.with(1)
begin
  o.with
rescue ArgumentError => e
  puts e.message
end
p o.define_singleton_method(:get, &h[:one])
p o.get, Box.new(1).get

q = Object.new
q.define_singleton_method(:pick, &h[:one]) if h.size == 2
p q.pick

def twice(x) = x * 2
q.define_singleton_method(:twice, &method(:twice))
p q.twice(4)

procs = [proc { :a }, proc { |x = 5| x }]
made = procs.map { |pr| t = Object.new; t.define_singleton_method(:run, &pr); t }
p made.map { |t| t.run }

class Maker
  def initialize(&b) = @b = b
  def make
    t = Object.new
    t.define_singleton_method(:run, &@b)
    t.run
  end
end
p Maker.new { 3 }.make, Maker.new { 4 }.make

n = Object.new
begin
  n.define_singleton_method(:none, &h[:none])
rescue ArgumentError => e
  puts e.message
end

# a Proc variable that holds nil is no block
maybe = proc { 1 } if h.empty?
begin
  n.define_singleton_method(:never, &maybe)
rescue ArgumentError => e
  puts e.message
end

# a call that has not run leaves the class's method, whatever its parameters
class Plain
  def label = :plain
end
pl = Plain.new
pl.define_singleton_method(:label, &h[:me]) if h.empty?
p pl.label
pl2 = Plain.new
pl2.define_singleton_method(:to_s, &[proc { "mine" }][0])
puts pl2.to_s, "#{pl2}"

# the Proc's parameters take any value, wherever the Proc was kept
$pair = proc { |(a, b), c| [a, b, c] }
$lam = lambda { |x, y = 5, *r| [x, y, r] }
q3 = Object.new
q3.define_singleton_method(:pair, &$pair)
q3.define_singleton_method(:lam, &($lam || nil))
p q3.pair([1, "2"], 3), q3.lam([1, 2]), q3.lam("s", :t, 2.5)
2.times do
  t = Object.new
  t.define_singleton_method(:pair, $pair)
  p t.pair([:a, nil], "c")
end

# the names Ruby calls by itself take a block where the program gives one
blk = {s: proc { |*a, &b| b ? b.call : "none" }}
named = Plain.new
named.define_singleton_method(:to_s, &blk[:s])
named.define_singleton_method(:inspect, &blk[:s])
named.define_singleton_method(:==, &blk[:s])
p named.to_s { "given" }, named.to_s, "#{named}", [named, 1][0].to_s { "boxed" }
p named.inspect { "shown" }, named, named == 1, named.==(1) { :eq }
def named.hash(*a, &b) = b ? b.call : 5
p named.hash { 6 }, named.hash

# until the definition has run, a name Ruby calls by itself runs the class's
# method, or Object's, also where another object defines the name
class Named
  def to_s = "class"
  def hash = 5
end
early = Named.new
p early.to_s, "#{early}", early.hash, early == early, early.inspect == early.inspect
early.define_singleton_method(:hash, &[proc { 9 }][0])
early.define_singleton_method(:to_s, &blk[:s])
early.define_singleton_method(:==, &blk[:s]) if h.empty?
early.define_singleton_method(:inspect, &blk[:s]) if h.empty?
p early.to_s, early.hash, early == early, early == 1
later = Named.new
p later.to_s
later.define_singleton_method(:to_s, &blk[:s])
p later.to_s { "given" }

h2 = {a: proc { |*a| ["d", a] }}
# boxed calls while the definition has not run
class Kept
  def run(x = 1) = ["c", x]
end
kept = Kept.new
kept.define_singleton_method(:run, &h2[:a]) if h.empty?
box = [kept, 2][h.size > 90 ? 1 : 0]
p box.run, box.run(7), box&.run, box.send(:run, 7), box.public_send(:run), box.respond_to?(:run), box.run { 1 }
table = { a: proc { :a }, b: proc { :b } }

# keywords ahead of the definition, to a class's own to_s and ==
class Worded
  def to_s(k: 0) = k.to_s
  def ==(other, k: 0) = [other, k]
end
wd = Worded.new
p wd.to_s(k: 7), wd.to_s, wd.==(1, k: 7), wd == 1
wd.define_singleton_method(:to_s, &table[:a])
wd.define_singleton_method(:==, &{ s: proc { |_| :same } }[:s])
p wd.to_s, wd == 1

# a definition a frozen object refuses leaves the one before it
fz = Object.new
table.each_value do |f|
  fz.define_singleton_method(:run, &f)
rescue FrozenError => e
  puts e.class
else
  fz.freeze
end
p fz.run
FIXED = Object.new
table.each_value do |f|
  FIXED.define_singleton_method(:run, &f)
  p FIXED.run
rescue FrozenError => e
  puts e.class
else
  FIXED.freeze if f.equal?(table[:a])
end
p FIXED.run
[proc { :one }, proc { :two }].each do |f|
  self.define_singleton_method(:by_main, &f)
  p by_main
end

# variables with the names of the made code
table.each_value do |f|
  __dsp_v = Object.new
  __dsp_v.define_singleton_method(:run, &f)
  p __dsp_v.run
end

# a dup has the class's method, or none
class Copied
  def run = :class
end
cp = Copied.new
cp.define_singleton_method(:run, &table[:a])
cp.define_singleton_method(:only, &table[:b])
p cp.run, cp.only, cp.dup.run
begin
  cp.dup.only
rescue NoMethodError => e
  p e.name
end
table.each_value do |f|
  t = Copied.new
  t.define_singleton_method(:run, &f)
  p t.run, t.dup.run
end

# a lambda that is only called, beside them
add = ->(x) { x + 1 }
p add.call(1), add.(2)

# beside such a method, a `redo` in the block of another of the object's own
def n.run(x, &b) = b.call(x)
tries = 0
p(n.run(1) { |x| tries += 1; redo if tries < 3; tries })

# a Proc a method chooses, given a block that is another
def choose(&b)
  add = ->(x) { x + 1 }
  add.call(2) > 9 ? b : add
end
ch = Object.new
ch.define_singleton_method(:run, choose(&proc { |x| x }))
p ch.run(2), ch.run(1.5), (ch.run("s") rescue $!.class)

# keywords to Object's own ==, === and to_s, ahead of the definition
def try
  yield
rescue ArgumentError => e
  e.message
end
kw = Object.new
p try { kw.==(k: 1) }, try { kw.==(kw, k: 1) }, try { kw.===(kw, k: 1) }, try { kw == kw }
p try { kw.to_s(k: 1) }
kw.define_singleton_method(:==, &{ e: proc { |*a, **k| [a, k] } }[:e])
kw.define_singleton_method(:===, &{ e: proc { |*a, **k| [k, a] } }[:e])
kw.define_singleton_method(:to_s, &{ s: proc { |**k| k.to_a.join } }[:s])
p kw.==(1, k: 2), kw.===(1, k: 2), kw.to_s(k: 1)

# a second argument that is no Proc raises where the call runs, and leaves the method there was
nv = Object.new
[nil, proc { :one }, 4, proc { :two }, nil].each do |v|
  nv.define_singleton_method(:run, v)
rescue TypeError => e
  puts e.message
else
  p nv.run
end
p nv.run
maybe = [3, proc { 1 }][h.size]
begin
  nv.define_singleton_method(:never, maybe)
rescue TypeError => e
  puts e.message
end
