# Custom Marshal serialization via marshal_dump and marshal_load (U format).

# Basic round-trip with proc/unmarshalable ivar skipped by marshal_dump
class ProcHolder
  attr_reader :name, :value
  def initialize(name, value, fn)
    @name = name
    @value = value
    @fn = fn
  end
  def marshal_dump
    [@name, @fn ? @fn.call : @value]
  end
  def marshal_load(arr)
    @name, @value = arr
    @fn = nil
    :ignored_return_value
  end
end

ph = ProcHolder.new("date", nil, -> { "2026-12-21" })
ph2 = Marshal.load(Marshal.dump(ph))
p [:basic, ph2.class, ph2.name, ph2.value]

# Private marshal_dump and marshal_load
class PrivCustom
  attr_reader :v
  def initialize(v); @v = v; end
  private
  def marshal_dump; [:priv, @v]; end
  def marshal_load(x); @v = x; end
end
pc = Marshal.load(Marshal.dump(PrivCustom.new(99)))
p [:priv, pc.class, pc.v]

# Shared references and self-reference inside dumped payload
class SelfRef
  attr_reader :seen
  def marshal_dump; [self, :ok]; end
  def marshal_load(a); @seen = [a[0].equal?(self), a[1]]; end
end
sr = Marshal.load(Marshal.dump(SelfRef.new))
p [:self_ref, sr.seen]

shared = ProcHolder.new("s", 7, nil)
pair = Marshal.load(Marshal.dump([shared, shared]))
p [:shared, pair[0].equal?(pair[1]), pair[0].value]

# Subclasses of Array, Hash, String, Struct, Data, and BasicObject
class SubArr < Array
  def marshal_dump; [:arr, to_a]; end
  def marshal_load(x); replace(x[1]); end
end
sa = Marshal.load(Marshal.dump(SubArr.new([1, 2, 3])))
p [:subarr, sa.class, sa]

class SubHash < Hash
  def marshal_dump; to_a; end
  def marshal_load(a); a.each { |k, v| self[k] = v }; end
end
sh = SubHash.new; sh[:a] = 10
sh2 = Marshal.load(Marshal.dump(sh))
p [:subhash, sh2.class, sh2[:a]]

class SubStr < String
  def marshal_dump; upcase; end
  def marshal_load(s); replace(s); end
end
ss = Marshal.load(Marshal.dump(SubStr.new("hello")))
p [:substr, ss.class, ss]

MyStruct = Struct.new(:x) do
  def marshal_dump; [x * 10]; end
  def marshal_load(a); self.x = a[0]; end
end
ms = Marshal.load(Marshal.dump(MyStruct.new(4)))
p [:struct, ms.class, ms.x]

MyData = Data.define(:x) do
  def marshal_dump; [x]; end
  def marshal_load(a); @loaded = a; end
  def loaded; @loaded; end
end
md = Marshal.load(Marshal.dump(MyData.new(5)))
p [:data, md.class, md.loaded]

class MyBO < BasicObject
  def marshal_dump; :bo; end
  def marshal_load(x); @x = x; end
  def x; @x; end
end
bo = ::Marshal.load(::Marshal.dump(MyBO.new))
p [:bo, bo.x]

# Reentrant Marshal.dump / Marshal.load
class Reent
  attr_reader :v
  def initialize(v); @v = v; end
  def marshal_dump; Marshal.dump(@v); end
  def marshal_load(s); @v = Marshal.load(s); end
end
p [:reent, Marshal.load(Marshal.dump(Reent.new({ a: [1, 2] }))).v]

# Error: returning an instance of the same class from marshal_dump
class SameClass
  def marshal_dump; self; end
end
begin
  Marshal.dump(SameClass.new)
rescue RuntimeError => e
  p [:same_cls, e.class, e.message]
end

class SameClassOther
  def initialize(x); @x = x; end
  def marshal_dump; @x; end
end
begin
  Marshal.dump(SameClassOther.new(SameClassOther.new(1)))
rescue RuntimeError => e
  p [:same_cls_other, e.class, e.message]
end

# Subclass returned from marshal_dump is allowed
class SubAllowed < SameClassOther
  def marshal_dump; :leaf; end
  def marshal_load(x); @x = x; end
  attr_reader :x
end
class Wrapper
  attr_reader :inner
  def initialize(x); @inner = x; end
  def marshal_dump; @inner; end
  def marshal_load(x); @inner = x; end
end
w = Marshal.load(Marshal.dump(Wrapper.new(SubAllowed.new(nil))))
p [:sub_allowed, w.inner.class, w.inner.x]

# Error: missing marshal_load checked before decoding payload
class OnlyDump
  def marshal_dump; 123; end
end
begin
  Marshal.load(Marshal.dump(OnlyDump.new))
rescue TypeError => e
  p [:no_load, e.class, e.message]
end

# Error: undefined class and module in U record
begin
  Marshal.load("\x04\x08U:\x12NoSuchMarshalX\x00".b)
rescue ArgumentError => e
  p [:undef_cls, e.class, e.message]
end

begin
  Marshal.load("\x04\x08U:\x0bKernel\x00".b)
rescue ArgumentError => e
  p [:mod_cls, e.class, e.message]
end

# Anonymous class with marshal_dump still raises TypeError
anon = Class.new { def marshal_dump; 1; end }
begin
  Marshal.dump(anon.new)
rescue TypeError => e
  p [:anon, e.class, e.message.start_with?("can't dump anonymous class")]
end

# Custom self.allocate is bypassed by Marshal.load, matching CRuby
class CustomAlloc
  @called = false
  class << self
    attr_accessor :called
    def allocate; @called = true; super; end
  end
  attr_reader :v
  def marshal_dump; :ok; end
  def marshal_load(x); @v = x; end
end
ca = Marshal.load(Marshal.dump(CustomAlloc.new))
p [:custom_alloc, CustomAlloc.called, ca.v]
