# Edge tests for Round-2 PR 5 optimizations:
# - sp_exc.c: raise/rescue message copy elimination, lazy msg_h, O(1) builtin class matching
# - sp_alloc.c/h: lock-free sp_gc_alloc_nogc (MT BigInt), unzeroed PolyArray inl[8]
# - sp_dsend.c: TLS direct-mapped method lookup cache + SP_DSEND_GUARDED dynamic invalidation

class CustomStdErr < StandardError; end
class CustomRunErr < RuntimeError; end
class CustomTopExc < Exception; end

module RetryTag; end
class TaggedErr < StandardError
  include RetryTag
end

# 1. Builtin StandardError subclasses: caught by specific class, parent, and bare rescue
[
  [StandardError, "std"],
  [RuntimeError, "rt"],
  [ArgumentError, "arg"],
  [KeyError, "key"],
  [StopIteration, "stop"],
  [CustomStdErr, "cstd"],
  [CustomRunErr, "crun"],
  [TaggedErr, "tagged"],
].each do |cls, msg|
  hit_bare = false
  begin
    raise cls, msg
  rescue
    hit_bare = true
  end
  hit_std = false
  begin
    raise cls, msg
  rescue StandardError => e
    hit_std = (e.message == msg && e.is_a?(cls) && e.is_a?(StandardError) && !e.is_a?(ScriptError))
  end
  puts "std #{cls}: bare=#{hit_bare} std=#{hit_std}"
end

# KeyError < IndexError, StopIteration < IndexError
begin
  raise KeyError, "k"
rescue IndexError => e
  puts "key_as_index=#{e.class}:#{e.message}:#{e.is_a?(IndexError)}:#{e.is_a?(TypeError)}"
end

begin
  raise StopIteration, "st"
rescue IndexError => e
  puts "stop_as_index=#{e.class}:#{e.message}:#{e.is_a?(IndexError)}:#{e.is_a?(ArgumentError)}"
end

# Errno::EWOULDBLOCK / Errno::EAGAIN canonical aliasing + IO::WaitReadable module rescue
begin
  raise Errno::EAGAIN, "again"
rescue Errno::EWOULDBLOCK => e
  puts "eagain_as_ewouldblock=#{e.is_a?(Errno::EAGAIN)}:#{e.is_a?(SystemCallError)}"
end

begin
  raise IO::EAGAINWaitReadable, "waitr"
rescue IO::WaitReadable => e
  puts "waitr_mod=#{e.is_a?(IO::WaitReadable)}:#{e.is_a?(IO::WaitWritable)}:#{e.is_a?(Errno::EAGAIN)}"
end

begin
  raise TaggedErr, "retry"
rescue RetryTag => e
  puts "user_mod=#{e.is_a?(RetryTag)}:#{e.is_a?(StandardError)}"
end

# 2. Non-StandardError exceptions MUST NOT be caught by bare rescue
[NoMemoryError, ScriptError, LoadError, NotImplementedError, SyntaxError, Exception, CustomTopExc].each do |cls|
  bare_caught = false
  top_caught = false
  begin
    begin
      raise cls, "nonstd"
    rescue
      bare_caught = true
    end
  rescue Exception => e
    top_caught = (e.is_a?(cls) && !e.is_a?(StandardError))
  end
  puts "nonstd #{cls}: bare=#{bare_caught} top=#{top_caught}"
end

# 3. Message semantics: frozen literals, mutable strings, copy isolation, dup, empty & NUL
begin
  raise "frozen_boom"
rescue RuntimeError => e
  m1 = e.message
  m2 = e.message
  fz_err = false
  begin
    m1 << "!"
  rescue FrozenError
    fz_err = true
  end
  puts "fsl: eq=#{m1 == 'frozen_boom'} id=#{m1.equal?(m2)} fz=#{m1.frozen?} fz_err=#{fz_err}"
end

# RuntimeError.new(s.dup): mutating s afterwards must NOT change e.message
orig = +"hello"
e_iso = RuntimeError.new(orig.dup)
orig << " world"
puts "iso: orig=#{orig} msg=#{e_iso.message}"

# RuntimeError.new(mutable_str): CRuby identity & in-place mutation parity
mut = +"alpha"
e_mut = RuntimeError.new(mut)
mut << "_beta"
m_mut = e_mut.message
m_mut << "_gamma"
puts "mut: same=#{m_mut.equal?(mut)} val=#{e_mut.message}"

# Lazy msg_h + Exception#dup shares message handle identically
begin
  raise +"dup_base"
rescue => e
  e2 = e.dup
  same_before = e.message.equal?(e2.message)
  e.message << "!"
  puts "dup: same=#{same_before} e=#{e.message} e2=#{e2.message}"
end

# Empty message vs no message vs embedded NUL
begin
  raise ""
rescue => e
  puts "empty: #{e.message.inspect} fz=#{e.message.frozen?}"
end

begin
  raise RuntimeError
rescue => e
  puts "nomsg: #{e.message.inspect}"
end

begin
  raise "a\0b"
rescue => e
  puts "nul: #{e.message.bytes.inspect}"
end

# Unread message re-raise
begin
  begin
    raise "reraised_msg"
  rescue => e
    raise
  end
rescue => e2
  puts "reraise: #{e2.message}"
end

# 4. Multi-threaded BigInt allocation stress (sp_gc_alloc_nogc without global heap lock)
threads = []
4.times do |tid|
  threads << Thread.new do
    acc = (1 << 72) + tid
    i = 0
    while i < 2000
      acc = (acc * 5 + 3) & ((1 << 120) - 1)
      i += 1
    end
    acc % 10007
  end
end
puts "mt_bigint=#{threads.map(&:value).join(',')}"

# 5. PolyArray creation (inline & grown) + GC
arrays = []
2000.times do |i|
  a = []
  a << i
  a << "s#{i % 7}"
  a << nil
  if i % 50 == 0
    10.times { |j| a << j }
  end
  arrays << a if i % 100 == 0
end
GC.start
puts "polyarr=#{arrays.length}:#{arrays[0].length}:#{arrays[1].length}:#{arrays[-1][1]}"

# 6. Dynamic send / public_send / method_missing + define_method & dynamic include activation
module DynMix
  def dyn_later(x) = "mixed:#{x}"
end

class DynBase
  def fixed(x) = "base:#{x}"
  def priv_m(x) = "priv:#{x}"
  private :priv_m
end

class DynSub < DynBase
  def self.activate_dyn = include(DynMix)
end

class DynMM < DynBase
  def method_missing(name, *args)
    "mm:#{name}:#{args.join(',')}"
  end
end

class DynMMSub < DynMM
  def self.activate_dyn = include(DynMix)
end

class DynFlex
  FLAG = ARGV.empty?
  define_method(:dyn_ok) { |x| "defm:#{x}" } if FLAG
  define_method(:dyn_no) { |x| "never:#{x}" } unless FLAG
end

sub = DynSub.new
mmsub = DynMMSub.new
flex = DynFlex.new
syms = [:fixed, :priv_m, :dyn_later, :always_missing, :dyn_ok, :dyn_no]
# Warm cache on fixed, private, and method_missing using runtime-variable symbols
puts "dsend1=#{sub.send(syms[0], 1)}"
puts "dsend2=#{sub.public_send(syms[0], 2)}"
puts "dsend3=#{sub.send(syms[1], 3)}"
priv_refused = false
begin
  sub.public_send(syms[1], 3)
rescue NoMethodError
  priv_refused = true
end
puts "dsend_priv_refused=#{priv_refused}"

# Call :dyn_later BEFORE dynamic include activation (must raise NoMethodError / hit method_missing)
before_err = false
begin
  sub.send(syms[2], 10)
rescue NoMethodError
  before_err = true
end
puts "dsend_before=#{before_err}"
puts "dsend_mm_before=#{mmsub.send(syms[2], 10)}"

# Call genuinely missing methods repeatedly on DynMMSub (cacheable method_missing)
puts "dsend_mm1=#{mmsub.send(syms[3], 1)}"
puts "dsend_mm2=#{mmsub.send(syms[3], 2)}"
puts "dsend_mm3=#{mmsub.send(syms[0], 9)}"

# Activate dynamic include — MUST immediately dispatch to newly mixed-in method!
DynSub.activate_dyn
DynMMSub.activate_dyn
puts "dsend_after1=#{sub.send(syms[2], 20)}"
puts "dsend_after2=#{sub.public_send(syms[2], 21)}"
puts "dsend_mm_after=#{mmsub.send(syms[2], 22)}"
puts "dsend_mm_still=#{mmsub.send(syms[3], 3)}"

# Conditional define_method
puts "dsend_flex_ok=#{flex.send(syms[4], 7)}"
flex_no_err = false
begin
  flex.send(syms[5], 7)
rescue NoMethodError
  flex_no_err = true
end
puts "dsend_flex_no=#{flex_no_err}"
