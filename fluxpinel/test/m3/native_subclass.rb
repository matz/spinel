require "strscan"
require "stringio"

# Plain StringScanner subclass without custom initialize (ActionDispatch::Journey::Scanner pattern)
class SimpleScanner < StringScanner
  HAS_PEEK_BYTE = method_defined?(:peek_byte)
  HAS_MISSING = method_defined?(:no_such_scanner_method)
  HAS_TO_S = method_defined?(:to_s)
  HAS_INIT_PUB = method_defined?(:initialize)
  HAS_INIT_PRIV = private_method_defined?(:initialize)

  def next_word
    scan(/\w+/)
  end
end

p [SimpleScanner::HAS_PEEK_BYTE, SimpleScanner::HAS_MISSING, SimpleScanner::HAS_TO_S,
   SimpleScanner::HAS_INIT_PUB, SimpleScanner::HAS_INIT_PRIV]
p SimpleScanner.instance_methods(false)

ss = SimpleScanner.new("hello world")
p [ss.class, ss.is_a?(StringScanner), StringScanner === ss, ss.next_word, ss.skip(/ /), ss.peek_byte, ss.rest, ss.eos?]
ss.terminate
p [ss.eos?, ss.inspect]

# StringScanner subclass with custom initialize, extra args, keywords, block, ivars, super on methods
class TaggedScanner < StringScanner
  attr_reader :tag, :extra

  def initialize(str, a, b, tag:, fixed_anchor: false)
    @before = "pre-#{a}"
    super(str, fixed_anchor: fixed_anchor)
    @tag = tag
    @extra = [a, b]
    yield self if block_given?
  end

  def pos=(n)
    @moves = (@moves || 0) + 1
    super
  end

  def moves = @moves
  def before = @before
end

yielded = nil
ts = TaggedScanner.new("foo\nbar", 1, 2, tag: :t1, fixed_anchor: true) { |x| yielded = x.tag }
p [ts.class, ts.tag, ts.extra, ts.before, yielded, ts.fixed_anchor?]
p [ts.scan(/foo/), ts.skip(/\n/), ts.scan(/\Abar/), ts.scan(/^bar/)]
ts.pos = 0
ts.pos = 4
p [ts.pos, ts.moves]
p [ts.instance_variable_defined?(:@tag), ts.instance_variable_defined?(:@nope), ts.instance_variables.sort]
p ts.remove_instance_variable(:@before)
p ts.instance_variable_defined?(:@before)

# Multi-level subclass, dup, clone (freeze: true/false/nil, singleton methods, ivars), and frozen ivar error
class DeepScanner < TaggedScanner
  def label = "#{@tag}:#{rest}"
end

ds = DeepScanner.new("abc def", 3, 4, tag: :deep)
ds.scan(/abc/)
def ds.only_on_ds = :sing

d = ds.dup
p [d.class, d.pos, d.rest, d.tag, d.extra, d.label, d.equal?(ds), d.respond_to?(:only_on_ds)]
d.scan(/ /)
p [ds.pos, d.pos]

ds.freeze
c1 = ds.clone
c2 = ds.clone(freeze: false)
c3 = d.clone(freeze: true)
c4 = ds.clone(freeze: nil)
p [c1.class, c1.frozen?, c1.tag, c1.only_on_ds]
p [c2.frozen?, c2.tag, c2.only_on_ds, c2.scan(/ /), c2.pos]
p [c3.frozen?, c4.frozen?, ds.dup.frozen?]
p(begin; ds.instance_variable_set(:@x, 1); :ok; rescue FrozenError; :frozen; end)
p(begin; ds.remove_instance_variable(:@tag); :ok; rescue FrozenError; :frozen; end)

# allocate and overridden self.new
class CustomNewScanner < StringScanner
  def self.new(str, label)
    obj = allocate
    obj.send(:initialize, str)
    obj.instance_variable_set(:@label, label)
    obj
  end
  attr_reader :label
end

cn = CustomNewScanner.new("xyz", "lbl")
p [cn.class, cn.scan(/xy/), cn.rest, cn.label]

# StringIO subclasses: plain, custom initialize, multi-level, ivars, inspect, printf, super splat
class PlainIO < StringIO
end

pio = PlainIO.new
pio.puts("one")
pio << "two"
pio.printf("-%d", 3)
p [pio.class, pio.is_a?(StringIO), pio.string, pio.pos]
p [PlainIO.method_defined?(:gets), PlainIO.method_defined?(:map), PlainIO.method_defined?(:no_such_io_method)]

class PrefixIO < StringIO
  attr_reader :prefix

  def initialize(prefix, init = +"")
    @prefix = prefix
    super(init)
  end

  def puts(*lines)
    lines.each do |line|
      write(@prefix)
      super(line)
    end
  end
end

class CountedIO < PrefixIO
  def write(*args)
    @writes = (@writes || 0) + 1
    super
  end
  attr_reader :writes
end

cio = CountedIO.new("> ")
cio.puts("a", "b")
cio2 = CountedIO.new("")
cio2.write("x", "y")
cio2.write("z")
p [cio.class, cio.is_a?(PrefixIO), cio.is_a?(StringIO), cio.string, cio.prefix]
p [cio2.string, cio2.writes]
p cio2.inspect.sub(/0x\h+/, "0xX")

# Recursive ivar inspect on native subclass
rio = PlainIO.new
rio.instance_variable_set(:@me, rio)
p rio.inspect.gsub(/0x\h+/, "0xX")

# an undefined initialize on a native subclass: new raises NoMethodError
class NoInitScanner < StringScanner
  undef_method :initialize
end
begin
  NoInitScanner.new("abc")
rescue NoMethodError => e
  puts "NoMethodError: #{e.message.sub(/0x\h+/, "0xX")}"
end

# clone copies the singleton class of a native subclass instance; the copy does not follow later changes of the source
class CopyScanner < StringScanner; end
src = CopyScanner.new("abc")
def src.x = 1
dup_src = src.dup
cl = src.clone
def src.x = 2
p [cl.x, src.x, dup_src.respond_to?(:x)]
module Ext; def e = :e; end
src.extend(Ext)
cl2 = src.clone
p [cl2.e, cl2.singleton_class.include?(Ext), cl2.dup.respond_to?(:e)]

# instance_variables_to_inspect that sets the ivar it lists, on a fresh native subclass instance
class ShownIO < StringIO
  def instance_variables_to_inspect
    @shown = 1
    [:@shown]
  end
end
p ShownIO.new("a").inspect.sub(/0x\h+/, "0xX")

# clone copies the singleton class's ivars (a copy, not shared), a long ancestry, and prepends in place
class SingScanner < StringScanner; end
sc = SingScanner.new("abc")
sc.singleton_class.instance_variable_set(:@v, 5)
cc = sc.clone
sc.singleton_class.instance_variable_set(:@v, 6)
p [cc.singleton_class.instance_variable_get(:@v), sc.singleton_class.instance_variable_get(:@v)]

mods = (1..65).map { |i| Module.new { define_method(:"m#{i}") { i } } }
many = SingScanner.new("x")
mods.each { |m| many.extend(m) }
mc = many.clone
p [mc.m1, mc.m65, mc.singleton_class.ancestors.first(66).zip(many.singleton_class.ancestors.first(66)).count { |a, b| a.to_s.sub(/0x\h+/, "") == b.to_s.sub(/0x\h+/, "") }]

pm = Module.new { def x = :prepended }
pre = SingScanner.new("p")
def pre.x = :own
pre.singleton_class.prepend(pm)
p [pre.x, pre.clone.x, pre.clone.singleton_class.include?(pm)]

# allocate still works when the program replaces the public new of the native class
class << StringScanner
  def new(*a)
    o = allocate
    o.send(:initialize, *a)
    o
  end
end
f = StringScanner.new("hello")
p [f.class, f.scan(/h/), f.rest]

# the ancestors of a clone's singleton class: itself, the prepends, the source's singleton class, the extends
module Pm2; end
module Em2; end
class K2 < StringScanner; end
ks = K2.new("z")
ks.extend(Em2)
ks.singleton_class.prepend(Pm2)
kc = ks.clone
kanc = kc.singleton_class.ancestors
p [kanc.take(4).map { |x| x.to_s.sub(/0x\h+/, "X") }, kanc[0].equal?(kc.singleton_class), kanc[2].equal?(ks.singleton_class)]
oo = Object.new
oo.extend(Em2)
p oo.clone.singleton_class.ancestors.take(3).map { |x| x.to_s.sub(/0x\h+/, "X") }

# a clone of a singleton class with prepends keeps the live source singleton class as its superclass
module PmL; def tag = [:pm, super]; end
module EmL; def tag = [:em, super]; end
class ObL; def tag = :ob; end
l_s = ObL.new; l_s.singleton_class.prepend(PmL); l_c = l_s.clone
l_s.singleton_class.class_eval { def tag = :redef }
def l_s.late = 1
p l_c.tag, l_c.respond_to?(:late)
l_cc = l_c.clone
l_s.singleton_class.class_eval { def tag = :redef2 }
p l_cc.tag, l_cc.respond_to?(:late)
l_s2 = ObL.new; l_s2.extend(EmL); l_s2.singleton_class.prepend(PmL); l_c2 = l_s2.clone
l_s2.singleton_class.class_eval { def tag = :r }
p l_c2.tag
class KL < StringScanner; def tag = :k; end
l_k = KL.new("z"); l_k.singleton_class.prepend(PmL); l_kc = l_k.clone
l_k.singleton_class.class_eval { def tag = :kr }
def l_k.late = 2
p l_kc.tag, l_kc.respond_to?(:late)
l_e = ObL.new; l_e.extend(EmL); l_ec = l_e.clone
l_e.singleton_class.class_eval { def tag = :changed }
p l_ec.tag, l_e.tag
l_a = ObL.new; def l_a.hi = :old; l_ac = l_a.clone; def l_a.hi = :new
p [l_a.hi, l_ac.hi]
l_f = ->(l) { l.map { |x| x.to_s.sub(/0x\h+/, "X") } }
p l_f.(l_kc.singleton_class.ancestors.take(4)), l_f.(l_cc.singleton_class.ancestors.take(4))


# dup and clone of a StringIO subclass keep the class and ivars and share the String and position
class CopyIO < PrefixIO
  attr_accessor :note
end
src_io = CopyIO.new("> ", +"ab\ncd\n")
src_io.note = :kept
src_io.gets
dio = src_io.dup
cio3 = src_io.clone
p [dio.class, cio3.class, dio.equal?(src_io), dio.prefix, cio3.note, dio.string.equal?(src_io.string)]
p [dio.pos, cio3.pos, dio.lineno]
p [dio.gets, src_io.pos, cio3.pos, src_io.lineno]
dio.puts("z")
p src_io.string
dio.close
p [dio.closed?, src_io.closed?, cio3.closed?]
def src_io.only_here = :sing
p [src_io.clone.only_here, src_io.dup.respond_to?(:only_here)]

class HookIO < StringIO
  attr_reader :log

  def initialize_copy(other)
    @log = [:copy, other.class]
    super
  end
end
hio = HookIO.new(+"xyz")
hio.read(1)
hd = hio.dup
p [hd.class, hd.log, hd.pos, hd.read]
