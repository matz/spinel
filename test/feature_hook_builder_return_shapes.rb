# spinel: not-cruby -- CRuby runs the hooks below; spinel raises NotImplementedError where it cannot, the .expected is authored
# A module's own append_features in a block of Class.new, left unrun: shapes whose super surely runs and passes the
# one class on go on; a default that may run code makes the include raise NotImplementedError.

# a rescue modifier or a begin inside the operand of a return: the super runs first
module RetRescue
  def self.append_features(base); return (super(base) rescue nil); end
  def a = :a
end
module RetBegin
  def self.append_features(base); return (begin; super(base); end); end
  def b = :b
end
K3 = Class.new { include RetRescue }
p K3.new.a
K4 = Class.new { include RetBegin }
p K4.new.b

# a proc or lambda literal inside an Array or a Hash default runs none of its body
module ProcInside
  def self.append_features(base, extra = [proc { 1 }], more = { a: [lambda { 2 }] }); super(base); end
  def c = :c
end
K5 = Class.new { include ProcInside }
p K5.new.c

# a splat of the block parameter, which the mixin leaves nil, and of locals that hold nil or []
module BlockSplat
  def self.append_features(base, &blk) = super(base, *blk)
  def d = :d
end
module EmptySplats
  def self.append_features(*args, e: [], f: nil, &blk) = super(*args, *e, *f, *blk)
  def e = :e
end
K6 = Class.new { include BlockSplat }
p K6.new.d
K7 = Class.new { include EmptySplats }
p K7.new.e

# an extended module's hook of `return super(target)` only passes the mixin on
module Fwd
  def append_features(target)
    return super(target)
  end
end
module ViaFwd
  extend Fwd
  def self.append_features(base) = super
  def f = :f
end
K8 = Class.new { include ViaFwd }
p K8.new.f

# a Range of Floats with no program `<=>`, and a Range of Integers
module Ranges
  def self.append_features(base, x = 1.0..2.0, y = (1..2)) = super(base)
  def g = :g
end
K9 = Class.new { include Ranges }
p K9.new.g

# pattern matching in a default calls the module's deconstruct: the include raises
$log = []
module Match
  def self.deconstruct = ($log << :d; [])
  def self.append_features(base, extra = (self in [])); super(base); end
  def h = :h
end
begin
  K1 = Class.new { include Match }
rescue NotImplementedError => e
  puts e.message
end

# a for loop in a default writes the parameter: the include raises
module ForTarget
  def self.append_features(base, extra = (for base in [nil]; end)); super(base); end
  def i = :i
end
begin
  K2 = Class.new { include ForTarget }
rescue NotImplementedError => e
  puts e.message
end
