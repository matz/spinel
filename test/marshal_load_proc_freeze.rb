# Marshal.load(source, proc, freeze: true)
class Pt; attr_accessor :n, :s; end
S1 = Struct.new(:a, :b); D1 = Data.define(:q); class AS < Array; end; class SS < String; end
a = ["s"]; pt = Pt.new; pt.n = [a, a]; pt.s = "str"
as = AS.new; as << "z"; h = Hash.new("def"); h["k"] = "v"
src = [pt, S1.new("m", ["n"]), D1.new("w"), as, SS.new("ss"), h, 1..2, "a".."b", 2**80, 1.5, :sym, nil, true, Time.at(0), 3r, "bin".b]
d = Marshal.dump(src)
o = Marshal.load(d, freeze: true)
p o.frozen?, o.map(&:frozen?)
p o[0].n.frozen?, o[0].n[0].frozen?, o[0].n[0][0].frozen?, o[0].s.frozen?, o[0].n[0].equal?(o[0].n[1])
p o[1].b.frozen?, o[3][0].frozen?, o[5]["k"].frozen?, o[5].default.frozen?
p o[15].encoding
q = Marshal.load(Marshal.dump(["dd", "dd".dup, { "dd" => 1 }]), freeze: true); p q[0].equal?(q[1])
c = []; c << c; r = Marshal.load(Marshal.dump(c), freeze: true); p r.frozen?, r[0].equal?(r)
log = []; Marshal.load(Marshal.dump([1, :a, :a, "x", { "k" => :v }, nil, 2.5, a, a, S1.new(1, 2), pt]), ->(x) { log << x.class; x }); p log
p Marshal.load(Marshal.dump([1, [2, "a"]]), proc { |x| x.is_a?(Integer) ? x * 10 : x })
p Marshal.load(Marshal.dump("a"), proc { 7 }), Marshal.load(Marshal.dump(["a"]), nil)
begin; Marshal.load(Marshal.dump(3), 3); rescue => e; p e.class, e.message; end
p Marshal.load(Marshal.dump([1,2]), proc { [3,4] })
p Marshal.load(Marshal.dump([1,2]), freeze: false).frozen?
p Marshal.load(Marshal.dump(["x"]), proc { |x| x.is_a?(String) ? x + "y" : x }, freeze: true).then { |z| [z, z.frozen?, z[0].frozen?] }
p Marshal.load(Marshal.dump([Kernel, Object]), freeze: true), Kernel.frozen?, Object.frozen?
class Fz; def initialize = @a = "x"; def freeze = raise("no"); attr_reader :a; end
z = Marshal.load(Marshal.dump(Fz.new), freeze: true); p z.frozen?, z.a.frozen?
class Ti; def initialize = (@a = [1, 2]; @h = { "a" => 1 }); attr_reader :a, :h; end
z = Marshal.load(Marshal.dump(Ti.new), freeze: true); p z.a.frozen?, z.h.frozen?
begin; z.a << 3; rescue => e; p e.class; end
def ld(s, &b) = Marshal.load(s, b)
p ld(Marshal.dump([1, "a"])) { |x| x.is_a?(String) ? x * 2 : x }
p ld(Marshal.dump(1))
pr = proc { |x| x }
pr.call(1)
p Marshal.load(Marshal.dump([1, "a", :b, 2.5]), pr)
class Pi; attr_accessor :a; def initialize = @a = [1]; end
p Marshal.load(Marshal.dump(Pi.new), proc { |x| x.is_a?(Integer) ? x + 1 : x }).a
begin; Marshal.load(Marshal.dump([1, 2]), proc { |x| raise "stop" if x == 2; x }); rescue => e; p e.message; end
p Marshal.load(Marshal.dump("a"), proc { |x| Marshal.load(Marshal.dump([x]), freeze: true) })
# the arguments are evaluated first, in order
def mark(x, v) = (puts(x); v)
begin; Marshal.load(mark("src", Marshal.dump(1)), mark("proc", 3), freeze: mark("freeze", true)); rescue NoMethodError; puts "no call"; end
IO.pipe do |r, w|
  w.write(Marshal.dump(["a"])); w.close
  p Marshal.load(mark("io", r), mark("nil", nil), freeze: true)
end
path = "marshal_load_proc_freeze.#{$$}.tmp"
File.binwrite(path, Marshal.dump(["b"]))
File.open(path, "rb") { |f| f.read; p Marshal.load(f, (f.rewind; nil), freeze: true) }
File.delete(path)
IO.pipe { |r, w| w.write(Marshal.dump("c")); w.close; p Marshal.load(r) }
# an answer of the proc's own, in a load that also has a shared container
class Two
  attr_reader :a, :u
  def initialize(a, u) = (@a = a; @u = u)
end
shared = [1, 2]
mine = [7, 8]
two = Marshal.load(Marshal.dump([Two.new(shared, shared), Two.new([5, 6], 1), shared]), proc { |x| x == [5, 6] ? mine : x })
p two[1].a, two[0].a.equal?(two[0].u), two[0].a.equal?(two[2])
# an Array of objects an instance variable holds is frozen too
class Plank
  def initialize(n) = @n = n
end
class Shelf
  def initialize = @planks = [Plank.new(1), Plank.new(2)]
  def size = @planks.size
  def add = @planks << Plank.new(3)
end
shelf = Marshal.load(Marshal.dump(Shelf.new), freeze: true)
begin; shelf.add; rescue FrozenError; puts "frozen"; end
p shelf.size
