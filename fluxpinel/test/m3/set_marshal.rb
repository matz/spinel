# frozen_string_literal: true

# 1. Marshal.load of a CRuby o:Set with @hash, before a require "set"
legacy = "\x04\bo:\bSet\x06:\n@hash{\x06I\"\rfarewell\x06:\x06ETT"
u = Marshal.load(legacy)
p legacy: [u.class, u.to_a, u.include?("farewell"), u.size, u.inspect]

# 2. Set.allocate and subclass allocate / initialize skipping super
s = Set.allocate
p alloc: [s.to_a, s.size, s.empty?, s.include?(1), s.inspect, [*s]]
s.add(42)
p alloc_add: [s.to_a, s.size, s.include?(42)]

class MySet < Set
  def initialize
    # (no call of super)
  end
end

ma = MySet.allocate
p my_alloc: [ma.class, ma.to_a, ma.size]
mn = MySet.new
mn.add(:ok)
p my_new: [mn.class, mn.to_a, mn.include?(:ok)]

# 3. Marshal.dump writes the bytes of CRuby, and Marshal.load reads them back
s1 = Set[1, 2, "three"]
d1 = Marshal.dump(s1)
r1 = Marshal.load(d1)
p dump1_bytes: d1.bytes, rt1: [r1.class, r1.to_a, r1 == s1]

# 4. compare_by_identity Set roundtrip + byte format
si = Set[1, 2].compare_by_identity
di = Marshal.dump(si)
ri = Marshal.load(di)
p ident_bytes: di.bytes, rt_ident: [ri.to_a, ri.compare_by_identity?]

# 5. Set with extra user instance variable (CRuby 4.0 `I o:Set` format)
se = Set["a"]
se.instance_variable_set(:@foo, 99)
de = Marshal.dump(se)
re = Marshal.load(de)
p extra_bytes: de.bytes, rt_extra: [re.to_a, re.instance_variable_get(:@foo)]

# 6. Set subclass Marshal dump + load
class SubSet < Set; end
ms = SubSet[10, 20]
dm = Marshal.dump(ms)
rm = Marshal.load(dm)
p sub_bytes: dm.bytes, rt_sub: [rm.class, rm.to_a]

# 7. Self-referential Set roundtrip
sr = Set.new
sr.add(sr)
dr = Marshal.dump(sr)
rr = Marshal.load(dr)
p recur: [rr.size, rr.include?(rr), rr.first.equal?(rr)]

# 8. A value other than true in @hash raises RuntimeError
bad = "\x04\bo:\bSet\x06:\n@hash{\x06I\"\x03x\x06:\x06ETF"
begin
  Marshal.load(bad)
rescue => e
  p bad_val: [e.class, e.message]
end

# 9. An instance variable @hash of the program is one of the outer `I`
# record, beside the @hash of the `o` record
[Set[1, 2], SubSet[3]].each do |s0|
  ["not_a_hash", { 99 => true }].each do |v|
    s0.instance_variable_set(:@hash, v)
    d = Marshal.dump(s0)
    r = Marshal.load(d)
    p user_hash: [d.bytes, r.class, r.to_a, r.instance_variable_get(:@hash)]
  end
end

# 10. Marshal.load calls no add or compare_by_identity of the program
$add_calls = 0
$cbi_calls = 0
class CountSet < Set
  def add(x) = ($add_calls += 1; super)
  def compare_by_identity = ($cbi_calls += 1; super)
end
c1 = CountSet[1, 2]
c2 = CountSet.new.compare_by_identity
c2 << "a"
$add_calls = 0
$cbi_calls = 0
r1 = Marshal.load(Marshal.dump(c1))
r2 = Marshal.load(Marshal.dump(c2))
p no_calls: [r1.class, r1.to_a, r2.to_a, r2.compare_by_identity?, $add_calls, $cbi_calls]
r1.add(3)
p after_load_add: [r1.to_a, $add_calls]

class ValidatedSet < Set
  def initialize(limit, *a)
    @limit = limit
    super(*a)
  end

  def add(x)
    raise "over the limit" if size >= @limit
    super
  end
end
vs = Marshal.load(Marshal.dump(ValidatedSet.new(5, [1, 2])))
p validated: [vs.class, vs.to_a, vs.instance_variable_get(:@limit)]

# 11. A Set subclass with marshal_dump and marshal_load: Marshal.load
# raises TypeError, as CRuby 4.0
class UserSet < Set
  def marshal_dump
    [:dumped, to_a]
  end

  def marshal_load(a)
    merge(a[1])
  end
end
du = Marshal.dump(UserSet[7, 8])
p user_set_bytes: du.bytes
begin
  Marshal.load(du)
rescue => e
  p user_set: [e.class, e.message]
end

# 12. Sets in a Set, each with an instance variable, under collections
outer = Set.new
3.times do |i|
  inner = Set["x#{i}", [i]]
  inner.instance_variable_set(:@tag, "t#{i}" * 3)
  outer << inner
end
GC.start
ro = Marshal.load(Marshal.dump(outer))
p nested: ro.map { |x| [x.to_a, x.instance_variable_get(:@tag)] }

# 13. Malformed o:Set streams raise TypeError (including zero-ivar and I-wrapped)
[
  "\x04\bo:\bSet\x00",
  "\x04\bo:\bSet\x06:\t@fooi\x06",
  "\x04\bIo:\bSet\x00\x06:\n@hash{\x06:\x06aT",
  "\x04\bo:\bSet\x06:\n@hash0",
  "\x04\bo:\bSet\x06:\n@hashT",
  "\x04\bo:\bSet\x06:\n@hashF",
  "\x04\bo:\bSet\x06:\n@hashi\x06",
].each_with_index do |raw, i|
  begin
    Marshal.load(raw)
    p [:malformed_ok, i]
  rescue => e
    p [:malformed_err, i, e.class, e.message]
  end
end
