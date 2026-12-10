# Non-trivial prepended `initialize` chains on Array, Hash, String, Time, and
# Fiber: blocks, lambdas in args, __LINE__ preservation, shadowed builtin names,
# early return without super, pre-super Hash writes, super(x, &nil_proc),
# Hash.new(1, **h, &pr), String.new keyword validation & order, Time dropped
# keywords, and Fiber block_given? / self.block_given? / iterator? with literal
# and &proc blocks.
$hlog = []
module HKeep
  def initialize(*a, **kw, &b)
    $hlog << [a, kw]
    self[:pre] = :kept
    super
    self[:post] = :also
  end
end
Hash.prepend(HKeep)
h1 = Hash.new(99)
p [h1[:pre], h1[:post], h1[:missing]]
h2 = Hash.new { |h, k| h[k] = k.to_s }
p [h2[:pre], h2[:post], h2[:foo]]
h3 = Hash.new(capacity: 4)
p [h3[:pre], h3[:post], h3[:missing]]
p((Hash.new(foo: 1) rescue [$!.class, $!.message]))
pr1 = proc { 1 }
pr0 = nil
hbad = { foo: 1 }
hcap = { capacity: 5 }
hbadcap = { capacity: "bad" }
p((Hash.new(1, **hbad, &pr1) rescue [$!.class, $!.message]))
p((Hash.new(1, **hbad, &pr0) rescue [$!.class, $!.message]))
p((Hash.new(1, **hcap, &pr0)[:missing] rescue [$!.class, $!.message]))
p((Hash.new(1, **hbadcap, &pr0) rescue [$!.class, $!.message]))
p((Hash.new(1, **hcap, &pr1) rescue [$!.class, $!.message]))
p Hash.new(1, **{ capacity: -1 }, &pr0)[:missing]
p((Hash.new(1, **{ foo: 1 }) { } rescue [$!.class, $!.message]))
p $hlog.length

$alog = []
module ALoud
  def initialize(*a, &b)
    $alog << a.length
    if a.length == 1 && a[0] == :skip
      push(:skipped)
      return
    end
    super
    push(:tail)
  end
end
Array.prepend(ALoud)
p Array.new(3) { |i| i * 10 }
p Array.new(2, :v)
p Array.new(:skip)
p Array.new(2, ->(x) { x * 2 }).map { |f| f.call(3) if f.respond_to?(:call) }
p Array.new(1, __LINE__)
module Box
  class Array; end
  def self.make
    ::Array.new(2, :x)
  end
end
p Box.make
p $alog

$slog = []
module SLoud
  def initialize(*a)
    $slog << a
    super
    concat("!")
  end
end
String.prepend(SLoud)
p String.new("hi")
p String.new
p String.new("kw", capacity: 10)
log_s = []
s_ord = String.new("hi", capacity: (log_s << :cap; 10), encoding: (log_s << :enc; "BINARY"))
p [s_ord, s_ord.encoding.name, log_s]
p((String.new("hi", foo: 1) rescue [$!.class, $!.message]))
def s_mk(l) = (l << :mk; "a")
log_s2 = []
p((String.new([s_mk(log_s2)].join, "a\"b": 1) rescue [$!.class, $!.message]))
p log_s2
p((String.new("hi", capacity: "bad") rescue [$!.class, $!.message]))
p $slog

$tlog = []
module TLoud
  def initialize(*a, **kw)
    $tlog << [a, kw]
    super(*a)
  end
end
Time.prepend(TLoud)
p Time.new(2000, 1, 2, in: "+09:00").year
p Time.new(2000, 1, 2, in: "+09:00").utc_offset == Time.new(2000, 1, 2).utc_offset
p $tlog

class Fiber
  module GivenCheck
    def initialize(**options, &block)
      @bg = [block_given?, self.block_given?, iterator?, self.iterator?]
      super(**options, &block)
    end
    attr_reader :bg
  end
end
Fiber.prepend(Fiber::GivenCheck)
f1 = Fiber.new { 42 }
p [f1.bg, f1.resume]
pr = proc { 99 }
f2 = Fiber.new(&pr)
p [f2.bg, f2.resume]

def cond_array_new(flag)
  k = Array if flag
  begin
    k.new(1)
  rescue => e
    [e.class.name]
  end
end
p cond_array_new(false)
p cond_array_new(true)

class Time
  def default_year_hash
    Hash.new { self.year }
  end
end
p Time.utc(2025, 1, 2).default_year_hash[:missing]

module ShadowKind
  module NilClass; end
  module Module; end
  class C
    extend NilClass
    extend Module
  end
  class D; end
  def self.test
    p [C.is_a?(NilClass), C.kind_of?(NilClass), C.instance_of?(NilClass)]
    p [D.is_a?(NilClass), C.is_a?(::NilClass)]
    k = C if false
    p [k.is_a?(NilClass), k.is_a?(::NilClass), k.is_a?(Module), k.is_a?(::Module), k.is_a?(Class)]
    k2 = C if true
    p [k2.is_a?(NilClass), k2.is_a?(::NilClass), k2.is_a?(Module), k2.is_a?(::Module), k2.is_a?(Class)]
    p [D.is_a?(Module), D.is_a?(::Module)]
  end
end
ShadowKind.test
p [ShadowKind::C.is_a?(ShadowKind::NilClass), ShadowKind::C.is_a?(NilClass), ShadowKind::D.is_a?(ShadowKind::NilClass)]
