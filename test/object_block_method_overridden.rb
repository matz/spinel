# Object's method that yields, or that a call gives a block, where a subclass has its own: the call runs the
# receiver's, from the base class's methods and on a receiver that may be either.

# the block takes what the method yields, and its value is used
class Object
  def part1(n = 1); yield "object", n; end
end
class BaseA
  def go; part1 { |x, n| puts x, n }; end
  def me; self.part1(2) { |x, n| puts x, n }; end
  def sum; t = 0; part1(3) { |x, n| t += n }; t; end
  def val; part1 { |x, n| x.size + n }; end
end
class SubA < BaseA
  def part1(n = 10); yield "sub", n; end
end
[BaseA.new, SubA.new].each { |b| b.go; b.me; p b.sum, b.val }

# break, next and return in the block
class Object
  def part2; yield 1; yield 2; :done; end
end
class BaseB
  def brk; part2 { |x| break x * 10 if x == 2 }; end
  def nxt; part2 { |x| next if x == 1; puts x }; end
  def ret; part2 { |x| return x }; 99; end
end
class SubB < BaseB
  def part2; yield 5; yield 2; :sub; end
end
[BaseB.new, SubB.new].each { |b| p b.brk, b.nxt, b.ret }

# a &block parameter, passed on, and a Symbol
class Object
  def part3(&b); b.call("object"); end
end
class BaseC
  def go; part3 { |x| puts x }; end
  def pass(&b); part3(&b); end
  def sym; part3(&:upcase); end
end
class SubC < BaseC
  def part3(&b); b.call("sub"); end
end
[BaseC.new, SubC.new].each { |b| b.go; b.pass { |x| puts x }; p b.sym }

# block_given?, with and without a block
class Object
  def part4; block_given? ? yield("object") : "none-object"; end
end
class BaseD
  def go; part4 { |x| x + "!" }; end
  def none; part4; end
  def none2; self.part4; end
end
class SubD < BaseD
  def part4; block_given? ? yield("sub") : "none-sub"; end
end
class Sub2D < BaseD; end
[BaseD.new, SubD.new, Sub2D.new].each { |b| p b.go, b.none, b.none2 }

# an override that does not yield, and a super out of one
class Object
  def part5; yield "object"; end
end
class BaseE
  def go; part5 { |x| puts x }; end
end
class MidE < BaseE
  def part5; "no yield"; end
end
class LeafE < MidE
  def part5; yield "leaf"; super; end
end
[BaseE.new, MidE.new, LeafE.new].each { |b| p b.go }

# keywords, and an override with other parameters
class Object
  def part6(a, k: 1, **o); yield a, k, o; end
end
class BaseF
  def initialize(v) = @v = v
  def go; part6(@v, k: 3, z: 4) { |a, k, o| p [a, k, o, @v] }; end
end
class SubF < BaseF
  def part6(a, *r, k: 2, **o); yield a, k, r; end
end
BaseF.new("x").go
SubF.new(2.5).go

# other types yielded and returned
class Object
  def part7; yield 1; end
end
class BaseG
  def go; part7 { |x| x + 1 }; end
  def s; part7 { |x| "s#{x}" }; end
end
class SubG < BaseG
  def part7; r = yield 2; [r]; end
end
class Sub3G < BaseG
  def part7; yield 2.5; nil; end
end
[BaseG.new, SubG.new, Sub3G.new].each { |b| p b.go; p b.s }

# an Enumerator where no block is given
class Object
  def part8; return to_enum(:part8) unless block_given?; yield 1; yield 2; end
end
class BaseH
  def go; part8 { |x| p x }; end
  def en; part8.to_a; end
end
class SubH < BaseH
  def part8; return to_enum(:part8) unless block_given?; yield 3; end
end
[BaseH.new, SubH.new].each { |b| b.go; p b.en }

# a block passed on by an override
class Object
  def part9(x); yield x; end
end
class BaseI
  def go; part9(1) { |x| p x; inner9 { |y| p y } }; end
  def inner9; yield :in; end
end
class SubI < BaseI
  def part9(x); yield x + 1; end
  def inner9; part9(5) { |z| yield z }; end
end
SubI.new.go; BaseI.new.go

# an ensure, a destructured parameter, and a raise in the block
class Object
  def part10; yield 1, 2; ensure; puts "ens"; end
end
class BaseJ
  def go; part10 { |a, (b, c), d| p [a, b, c, d]; raise "x" }; rescue => e; puts e.message; end
end
class SubJ < BaseJ
  def part10; yield [3, [4, 5], 6]; end
end
SubJ.new.go; BaseJ.new.go

# an exception, a Struct and an Array subclass
class Object
  def part11; yield 1; end
end
class ErrK < StandardError
  def go; part11 { |x| p x }; end
end
class Err2K < ErrK
  def part11; yield 2; end
end
class StK < Struct.new(:a)
  def go; part11 { |x| p x + a }; end
end
class St2K < StK
  def part11; yield 20; end
end
class ArrK < Array
  def go; part11 { |x| p x + size }; end
end
class Arr2K < ArrK
  def part11; yield 30; end
end
ErrK.new.go; Err2K.new.go; StK.new(1).go; St2K.new(1).go; ArrK.new([1]).go; Arr2K.new([1]).go

# a receiver that may be either
class Object
  def each_part; yield "object"; end
end
class BaseL
  def initialize(n) = @n = n
  attr_reader :n
end
class SubL < BaseL
  def each_part; yield "sub"; end
end
class BoxL
  # @rbs @b: BaseL
  def initialize(b)
    @b = b
  end
  def go
    @b.each_part { |x| puts x }
  end
end
BoxL.new(BaseL.new(1)).go
BoxL.new(SubL.new(2)).go
# @rbs b: BaseL
def run(b)
  b.each_part { |x| puts x }
end
run(BaseL.new(1))
run(SubL.new(1))
a = [BaseL.new(1)]
a << SubL.new(3)
a.each { |o| o.each_part { |x| puts x } }
h = { 1 => BaseL.new(1), 2 => SubL.new(2) }
h.each_value { |o| o.each_part { |x| puts x } }
s = Struct.new(:b).new(SubL.new(4))
s.b.each_part { |x| puts x }
c = BaseL.new(1).then { |z| ARGV.empty? ? SubL.new(z.n) : z }
c.each_part { |x| puts x }

# a subclass whose method no object runs: Object's still gets its block
class Object
  def lone(*); [:object, yield(1)]; end
  define_method(:lone_dm) { |&b| [:object, b.call(1)] }
end
class BaseM
  def go; lone { |x| x + 5 }; end
  def me; self.lone_dm { |x| x + 6 }; end
end
class SubM < BaseM
  def lone(*); [:sub, yield(9)]; end
  def lone_dm; [:sub, yield(9)]; end
end
p BaseM.new.go, BaseM.new.me
BaseM.new.lone { |x| p x }
