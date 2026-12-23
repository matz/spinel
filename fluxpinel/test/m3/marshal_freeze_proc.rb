# Marshal.load with freeze: and with a proc
class Pt; attr_accessor :n; end
class Lm; attr_reader :x; def marshal_dump = ["d"]; def marshal_load(a); @x = a[0]; @y = a; end; end

S1 = Struct.new(:a, :b); D1 = Data.define(:q); class AS < Array; end; class SS < String; end; class HS < Hash; end
a = ["s"]; pt = Pt.new; pt.n = [a, a]
as = AS.new; as << "z"; hs = HS.new; hs["q"] = "w"; h = Hash.new("def"); h["k"] = "v"
src = [pt, Lm.new, S1.new("m", ["n"]), D1.new("w"), as, SS.new("ss"), hs, h, 1..2, "a".."b", 2**80, 1.5, :sym, nil, true, Time.at(0), 3r, "bin".b]
fr = nil
fr = ->(o, seen = {}.compare_by_identity) {
  return if seen[o]; seen[o] = 1
  puts "#{o.class} #{o.frozen?}"
  case o
  when Array then o.each { fr.(_1, seen) }
  when Hash then o.each { |k, v| fr.(k, seen); fr.(v, seen) }; fr.(o.default, seen)
  when Struct then o.each { fr.(_1, seen) }
  end
  o.instance_variables.each { |i| fr.(o.instance_variable_get(i), seen) }
}
d = Marshal.dump(src)
o = Marshal.load(d, freeze: true); fr.(o)
p o[0].n[0].equal?(o[0].n[1])
q = Marshal.load(Marshal.dump(["dd", "dd".dup, { "dd" => 1 }]), freeze: true); p q[0].equal?(q[1])
c = []; c << c; r = Marshal.load(Marshal.dump(c), freeze: true); p r.frozen?, r[0].equal?(r)
log = []; Marshal.load(Marshal.dump([1, :a, :a, "x", { "k" => :v }, nil, 2.5, a, a, S1.new(1, 2), pt]), ->(x) { log << x.class; x }); p log
p Marshal.load(Marshal.dump([1, [2, "a"]]), proc { |x| x.is_a?(Integer) ? x * 10 : x })
p Marshal.load(Marshal.dump("a"), proc { 7 }), Marshal.load(Marshal.dump(["a"]), nil)
class Cl; def call(x) = x; end; p Marshal.load(Marshal.dump(3), Cl.new)
begin; Marshal.load(Marshal.dump(3), 3); rescue => e; p e.class, e.message; end
begin; Marshal.load(Marshal.dump(3), nope: 3); rescue => e; p e.class, e.message; end
require "stringio"; p Marshal.load(StringIO.new(Marshal.dump(["x"])), freeze: true).frozen?
