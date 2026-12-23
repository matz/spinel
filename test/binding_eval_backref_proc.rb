class SB < String
  def set_block_back_references(block, match_data)
    block.binding.eval("proc { |m| $~ = m }").call(match_data)
  end

  def gsub(*args, &block)
    if block
      r = to_str.gsub(*args) do |x|
        set_block_back_references(block, $~)
        block.call(x)
      end
      SB.new(r)
    else
      to_str.gsub(*args)
    end
  end
end

s = SB.new("hello world")
p s.gsub(/o/) { |m| "[#{$~[0]}#{$~.pre_match.size}]" }
p s.gsub(/l+/) { $~[0].upcase }
p s.gsub(/(w)(o)/) { "#{$2}#{$1}" }

def in_method(s)
  "zz" =~ /z/
  r = s.gsub(/(l)(l)?/) { "<#{$1}#{$2.inspect}>" }
  [r, $~[0]]
end
p in_method(s)

p s.gsub(/x/) { "never" }
p s.gsub(/o/) { "0" }

# the block is evaluated once, and the made proc returns what it was given
$made = 0
def make
  $made += 1
  proc { $~ && $~[0] }
end
p make.binding.eval("proc { |m| $~ = m }").call("abc".match(/b/))
p $made

# a method given no block has nil, which has no binding
def set(b, m) = b.binding.eval("proc { |m| $~ = m }").call(m)
def with(&b) = set(b, "a".match(/a/))
p with { }
begin
  with
rescue NoMethodError => e
  p e.message
end

# the frame is the one the block was made in, whether or not the block reads $~
def make_setter(b) = b.binding.eval("proc { |m| $~ = m }")
def go(&b) = b
def two
  "x-y" =~ /-/
  quiet = go { 1 }
  reader = go { $~ && $~[0] }
  make_setter(quiet).call("abc".match(/b/))
  p $~[0]
  make_setter(reader).call("abc".match(/c/))
  p $~[0], reader.call
end
two

# the calling method keeps its own match
def caller_keeps(b)
  "keep" =~ /ee/
  make_setter(b).call("other".match(/th/))
  $~[0]
end
def maker
  quiet = go { 1 }
  p caller_keeps(quiet)
  p $~[0]
end
maker

# a proc that sets $~ itself sets its frame's
def direct
  set = proc { |m| $~ = m }
  set.call("zz".match(/z/))
  $~[0]
end
p direct

# a Proc made from no block has no binding
def c_level(b)
  make_setter(b)
rescue ArgumentError => e
  p e.message
end
c_level(go(&:upcase))
c_level({ 1 => 2 }.to_proc)
c_level(go { 1 } >> go { 2 })

# a Method's proc has a binding, of a frame this method does not read
def ident(x) = x
def of_method(b)
  "mm" =~ /m/
  [make_setter(b).call("abc".match(/b/)), $~[0]]
end
p of_method(go(&method(:ident)))
p of_method(go(&5.method(:+)))

# a safe navigation keeps its own dispatch
n = nil
p n&.binding&.eval("proc { |m| $~ = m }")

# a value that is not always a Proc keeps its own call
x = ARGV.size > 5
v = x ? proc { } : 5
p(x ? v.binding.eval("proc { |m| $~ = m }") : :boxed)

# a setter a parameter's default makes has the block's frame
def defaulted
  "y" =~ /y/
  yield
  p $~ && $~[0]
end
def of_default
  "c" =~ /c/
  defaulted { |pr = make_setter(proc { })| pr.call("z".match(/z/)); p $~ && $~[0] }
  p $~ && $~[0]
end
of_default

# a receiver written in the call, and a Symbol's proc, which has no binding
def row(label)
  r = yield
  r.call("z".match(/z/))
  p [label, $~&.to_a]
rescue ArgumentError => e
  p [label, e.message]
end
def lit(c)
  "qq" =~ /q/
  row(1) { proc { 1 }.binding.eval("proc { |m| $~ = m }") }
  row(2) { lambda { }.binding.eval("proc { |m| $~ = m }") }
  row(3) { (-> { }).binding.eval("proc { |m| $~ = m }") }
  row(4) { Proc.new { }.binding.eval("proc { |m| $~ = m }") }
  row(5) { proc do $~ end.binding.eval("proc { |m| $~ = m }") }
  row(6) { (c ? proc { } : proc { 2 }).binding.eval("proc { |m| $~ = m }") }
  row(7) { proc { }.binding.eval("proc { |m| $~ = m }").binding.eval("proc { |m| $~ = m }") }
  row(8) { proc(&:a).binding.eval("proc { |m| $~ = m }") }
  row(9) { :a.to_proc.binding.eval("proc { |m| $~ = m }") }
  row(10) { "a".to_sym.to_proc.binding.eval("proc { |m| $~ = m }") }
  row(11) { :+.to_proc.binding.eval("proc { |m| $~ = m }") }
  p $~&.to_a
end
lit(ARGV.empty?)
p proc { 1 }.binding.eval("proc { |m| $~ = m }").call(nil)

def setter_of(b) = b.binding.eval("proc { |m| $~ = m }")
def forward(&b) = setter_of(b)
def held
  q = :a.to_proc
  row(12) { q.binding.eval("proc { |m| $~ = m }") }
  s = proc(&:a)
  row(13) { s.binding.eval("proc { |m| $~ = m }") }
  u = "a".to_sym.to_proc
  row(14) { u.binding.eval("proc { |m| $~ = m }") }
  row(15) { setter_of(:a.to_proc) }
  row(16) { setter_of("a".to_sym.to_proc) }
  row(17) { forward(&:a) }
  row(18) { forward { } }
end
held

# a Symbol or a Hash given with `&` has no binding either; a Proc given with `&` keeps its own
def amp_row(label)
  r = yield
  r.call("z".match(/z/))
  p [label, $~&.to_a]
rescue ArgumentError => e
  p [label, e.message]
end
def amp(s, h)
  "qq" =~ /q/
  amp_row(1) { amp_set(&"a".to_sym.to_proc) }
  amp_row(2) { amp_set(&s.to_sym) }
  amp_row(3) { amp_set(&{ 1 => 2 }) }
  amp_row(4) { amp_fwd(&s.to_sym) }
  amp_row(5) { amp_fwd(&h) }
  amp_row(6) { amp_set(&s.intern) }
  x = s.empty? ? :a : proc { }
  amp_row(7) { amp_set(&x) }
  y = s.empty? ? { 1 => 2 } : proc { }
  amp_row(8) { amp_set(&y) }
  z = s.empty? ? nil : :b
  amp_row(9) { amp_set(&z) }
  amp_row(10) { amp_set(&method(:p)) }
  amp_row(11) { amp_set(&proc { }) }
end
def amp_set(&q) = q.binding.eval("proc { |m| $~ = m }")
def amp_fwd(&q) = amp_set(&q)
amp("a", { 1 => 2 })

# the frame a proc's binding sets is its maker's own, whatever the maker takes: the method that called the maker
# keeps its match
def set_from_here(set)
  "set" =~ /e/
  set.call("zz".match(/z/))
end
def mk_plain = proc { 1 }
def mk_blk(&b) = proc { 1 }
def mk_blk_called(&b)
  b.call
  proc { 1 }
end
def mk_yields
  yield
  proc { 1 }
end
def mk_yields_if
  yield if block_given?
  lambda { 1 }
end
def mk_return(&b)
  return proc { 1 }
end
def mk_default(a = proc { 1 }) = a
def mk_default_blk(a: proc { 1 }, &b) = a
def mk_in_block(&b) = proc { proc { 1 } }.call
def mk_rec(n) = n == 0 ? proc { 1 } : mk_rec(n - 1)
define_method(:mk_defined) { proc { 1 } }
define_method(:mk_defined_blk) { |&b| proc { 1 } }
class Maker
  attr_reader :pr
  def initialize(&b)
    @pr = proc { 1 } if b
  end
  define_method(:defined) { proc { 1 } }
  def go(&b) = proc { 1 }
  def self.cgo(&b) = proc { 1 }
end
class SubMaker < Maker
  def go(&b) = super
end
def kept
  "keep" =~ /ee/
  r = yield
  set_from_here(r.binding.eval("proc { |m| $~ = m }"))
  $~[0]
end
p kept { mk_plain }
p kept { mk_blk }
p kept { mk_blk {} }
p kept { mk_blk_called { 2 } }
p kept { mk_yields { 2 } }
p kept { mk_yields_if }
p kept { mk_return {} }
p kept { mk_default }
p kept { mk_default_blk {} }
p kept { mk_in_block {} }
p kept { mk_rec(2) }
p kept { mk_defined }
p kept { mk_defined_blk {} }
p kept { Maker.new.defined }
p kept { Maker.new {}.pr }
p kept { Maker.new.go {} }
p kept { Maker.cgo {} }
p kept { SubMaker.new.go {} }
p kept { send(:mk_blk) {} }
