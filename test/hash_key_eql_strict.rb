# spinel: int64
# spinel: share
require "ostruct"

r1 = Rational(1 << 80, 3)
r2 = Rational(1 << 80, 3)
p [[r1, r2].uniq.length, ({r1 => :bigrat})[r2]]

o1 = OpenStruct.new(a: 1, b: "x")
o2 = OpenStruct.new(a: 1, b: "x")
o3 = OpenStruct.new(a: 1.0, b: "x")
p [[o1, o2, o3].uniq.length, ({o1 => :os})[o2], ({o1 => :os})[o3]]

t1 = Process.times
p [[t1, t1].uniq.length, ({t1 => :tms})[t1]]

h1 = {1 => 1}
h2 = {1 => 1.0}
h3 = {1 => 1}
hm = {h1 => :hit}
p [hm[h2], hm[h3], [h1, h2, h3].uniq.length]

tm1 = Time.at(1000)
tm2 = Time.at(2000)
tr1 = tm1..tm2
tr2 = Time.at(1000)..Time.at(2000)
p [[tr1, tr2].uniq.length, ({tr1 => :tr})[tr2]]

class BoxKey
  include Comparable
  attr_reader :v
  def initialize(v); @v = v; end
  def <=>(o); @v <=> o.v; end
  def hash; @v.hash; end
  def eql?(o); o.is_a?(BoxKey) && @v.eql?(o.v); end
end
or1 = BoxKey.new(1)..BoxKey.new(2)
or2 = BoxKey.new(1)..BoxKey.new(2)
or3 = BoxKey.new(1)..BoxKey.new(2.0)
p [[or1, or2, or3].uniq.length, ({or1 => :or})[or2], ({or1 => :or})[or3]]

class FlexKey
  attr_reader :v
  def initialize(v); @v = v; end
  def hash; @v.hash; end
  def eql?(o)
    other = o.is_a?(FlexKey) ? o.v : o
    @v.eql?(other)
  end
end
fk = FlexKey.new(42)
p [fk.eql?(42), ({fk => :flex})[42], ({42 => :int})[fk], ({fk => :flex})[FlexKey.new(42)]]

nan = Float::NAN
p [nan.eql?(nan), ({nan => :nan})[nan]]

# Exercise typed Int->String and String->String Hash allocations under GC stress
ih = {}
sh = {}
60.times do |i|
  ih[i] = +"v#{i}"
  sh["k#{i}"] = +"w#{i}"
end
p [ih.to_a.length, ih.dup.length, ih.merge({999 => +"z"}).length]
p [sh.dup.length, sh.merge({"z" => +"q"}).length]
