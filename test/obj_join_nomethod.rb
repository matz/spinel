# Objects of two subclasses held at their base: a call or an `op=` no class
# answers raises NoMethodError naming the object's own class, and an
# attribute's `||=` / `&&=` runs the subclass's own reader and writer. Each
# case has its own classes, so no case widens another's slots.

# a call no class answers, on a local
class NBase; def tag = "base"; end
class NA < NBase; def tag = "na"; end
class NB < NBase; def tag = "nb"; end
[true, false].each do |f|
  x = f ? NA.new : NB.new
  begin
    x.nope
  rescue NoMethodError => e
    puts e.message
  end
end

# an `op=` no class answers: a local, an @ivar, a @@cvar, a $global, an attribute
class OBase; def tag = "base"; end
class OA < OBase; def tag = "oa"; end
class OB < OBase; def tag = "ob"; end
class OBox
  attr_accessor :v
  @@c = nil
  def initialize(f) = @v = (f ? OA.new : OB.new)
  def bump = (@v += 1)
  def self.bump(o)
    @@c = o
    @@c += 1
  end
end
[true, false].each do |f|
  o = f ? OA.new : OB.new
  begin
    o += 1
  rescue NoMethodError => e
    puts "local: #{e.message}"
  end
  b = OBox.new(f)
  begin
    b.bump
  rescue NoMethodError => e
    puts "ivar: #{e.message}"
  end
  begin
    OBox.bump(o)
  rescue NoMethodError => e
    puts "cvar: #{e.message}"
  end
  $og = o
  begin
    $og += 1
  rescue NoMethodError => e
    puts "global: #{e.message}"
  end
  begin
    b.v *= 2
  rescue NoMethodError => e
    puts "attribute: #{e.message}"
  end
  puts b.v.tag
end

# an attribute's `||=` and `&&=`, one subclass defining the writer or the reader again
class WBase
  attr_accessor :v
  def initialize = @v = nil
end
class WA < WBase
  def v=(x)
    @v = x.to_i * 10
  end
end
class WB < WBase; end
[true, false].each do |f|
  w = f ? WA.new : WB.new
  w.v ||= 7
  p w.v
  w.v &&= 2
  p w.v
end
class RBase
  def initialize = @v = nil
  def v = @v
  def v=(x)
    @v = x
  end
end
class RA < RBase
  def v = (@v || 0) + 1
end
class RB < RBase; end
[true, false].each do |f|
  r = f ? RA.new : RB.new
  r.v ||= 7
  p r.v
end

# the operand an `op=` no class answers is the error's argument
class GBase; end
class GA < GBase; end
class GB < GBase; end
[true, false].each do |f|
  g = f ? GA.new : GB.new
  begin
    g += 5
  rescue NoMethodError => e
    p e.args
  end
end

# an `op=` on a family that includes Comparable, and a call on one under BasicObject
class CmpBase
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = n <=> o.n
end
class CmpA < CmpBase; end
class CmpB < CmpBase; end
class CmpBox
  def initialize(f) = @v = (f ? CmpA.new(1) : CmpB.new(2))
  def bump
    @v += 1
  rescue NoMethodError => e
    puts e.message
  end
end
[true, false].each { |f| CmpBox.new(f).bump }
class BBase < BasicObject; end
class BA < BBase; end
class BB < BBase; end
[true, false].each do |f|
  bo = f ? BA.new : BB.new
  begin
    bo.nope
  rescue ::NoMethodError => e
    puts e.message
  end
end

# a call no class answers as the condition of a value-producing if, ternary or interpolation
class DBase; end
class DA < DBase; end
class DB < DBase; end
def dpick(o) = (o.nope ? 1 : 2.5)
def dword(o) = ("y" if o.flag)
[true, false].each do |f|
  d = f ? DA.new : DB.new
  p((dpick(d) rescue $!.message))
  p((dword(d) rescue $!.message))
  p(("#{d.flag ? 1 : 2.5}" rescue $!.message))
end
