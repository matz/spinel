# Subclasses of Time (such as TZInfo::TimeWithOffset) support class
# constructors (.at, .now, .utc, .gm, .local, .mktime, .new, .allocate),
# instance variables, super in initialize and overridden Time methods,
# dup/clone, and Time arithmetic/comparisons.
require "time"

class TimeWithTag < Time
  attr_accessor :tag

  def set_tag(v)
    @tag = v
    self
  end

  def zone
    @tag ? @tag : super
  end

  def localtime(*args)
    super
    @tag = nil
    self
  end

  def getlocal(*args)
    r = super
    r.tag = :cleared if r.is_a?(TimeWithTag)
    r
  end
end

class CustomInitTime < Time
  attr_reader :label

  def initialize(y, m, d, label:)
    super(y, m, d, 0, 0, 0, "+00:00")
    @label = label
  end
end

t = TimeWithTag.at(1_700_000_000, in: "+02:00").set_tag("CEST")
p [t.class, t.is_a?(Time), t.to_i, t.utc_offset, t.zone, t.tag]

d = t.dup
c = t.clone
p [:dup, d.class, d.to_i, d.tag]
p [:clone, c.class, c.to_i, c.tag]

gu = t.getutc
gg = t.getgm
gl = t.getlocal(-18000)
p [:get, gu.class, gu.utc?, gg.class, gg.utc?, gl.class, gl.utc_offset, gl.tag]

t.localtime(-21600)
p [:localtime, t.class, t.utc_offset, t.tag]

t2 = TimeWithTag.utc(2026, 12, 21, 18, 0, 0)
p [:utc_ctor, t2.class, t2.utc?, t2.iso8601]

t3 = TimeWithTag.local(2026, 12, 21, 12, 0, 0)
p [:local_ctor, t3.class, t3.year, t3.month, t3.day]

t4 = TimeWithTag.new(2026, 12, 21, 12, 0, 0, "+00:00")
p [:new_ctor, t4.class, t4.iso8601]

t5 = TimeWithTag.now
p [:now_ctor, t5.class, t5.is_a?(Time)]

t6 = CustomInitTime.new(2026, 12, 21, label: "solstice")
p [:custom_init, t6.class, t6.iso8601, t6.label]

p [:arith, (t2 + 60).class, (t2 + 60).to_i - t2.to_i, (t2 - 60).class, t2 - t4]
p [:cmp, t2 > t, t == t.dup, t2 <=> t]
p [:alloc, TimeWithTag.allocate.class]
p [:round, t2.round.class, t2.round.to_i == t2.to_i]
p [:to_a, t2.to_a[0, 6]]
p [:resp, TimeWithTag.respond_to?(:at), TimeWithTag.respond_to?(:now), TimeWithTag.respond_to?(:utc)]

tm = TimeWithTag.utc(2026, 12, 21, 18, 0, 0).set_tag("UTC")
rt = Marshal.load(Marshal.dump(tm))
p [:marshal, rt.class, rt.to_i == tm.to_i, rt.utc?, rt.tag]

# super in initialize returns self and rejects double initialization
class ReturnSuperTime < Time
  attr_reader :sup_same

  def initialize(y)
    @sup_same = super(y, 1, 1, 0, 0, 0, "+00:00").equal?(self)
  end
end
rs = ReturnSuperTime.new(2025)
p [:super_ret, rs.sup_same, rs.year]

class DoubleInitTime < Time
  def initialize
    super(2020)
    super(2021)
  end
end
begin
  DoubleInitTime.new
rescue => e
  p [:double_init, e.class, e.message]
end

al = TimeWithTag.allocate
p [:alloc_init1, al.send(:initialize, 2020, 1, 1, 0, 0, 0, "+00:00").equal?(al), al.year]
[al, rt, t.dup, t.clone, t.getutc, TimeWithTag.at(0)].each_with_index do |inst, idx|
  begin
    inst.send(:initialize, 2021)
  rescue => e
    p [:reinit, idx, e.class, e.message]
  end
end

# initialize_copy / initialize_dup / initialize_clone hooks and freeze ordering
class CopyHookTime < Time
  attr_reader :log

  def initialize_copy(orig)
    super
    @log = [:copy, orig.object_id != object_id, frozen?, orig.frozen?]
  end
end
ct = CopyHookTime.at(1000).utc
p [:dup_hook, ct.dup.log]
ct.freeze
p [:clone_frozen_hook, ct.clone.log, ct.clone.frozen?]
p [:clone_unfreeze_hook, ct.clone(freeze: false).log, ct.clone(freeze: false).frozen?]
ct2 = CopyHookTime.at(1000).utc
p [:clone_force_freeze_hook, ct2.clone(freeze: true).log, ct2.clone(freeze: true).frozen?]

class DupCloneHookTime < Time
  attr_reader :seen

  def initialize_dup(orig)
    @seen = [:dup, orig.object_id != object_id]
    super
  end

  def initialize_clone(orig, freeze: nil)
    @seen = [:clone, freeze, frozen?]
    super
  end
end
dc = DupCloneHookTime.at(1000).utc
p [:init_dup, dc.dup.seen]
p [:init_clone_default, dc.clone.seen]
p [:init_clone_true, dc.clone(freeze: true).seen, dc.clone(freeze: true).frozen?]

# Recursive Marshal.dump of Time subclasses raises RuntimeError; shared links still work
rec = TimeWithTag.at(0).utc
rec.tag = rec
begin
  Marshal.dump(rec)
rescue => e
  p [:rec_dump, e.class, e.message]
end
rec.tag = :recovered
p [:after_rec_dump, Marshal.load(Marshal.dump(rec)).tag]

m1 = TimeWithTag.at(1).utc
m2 = TimeWithTag.at(2).utc
m1.tag = m2
m2.tag = m1
begin
  Marshal.dump(m1)
rescue => e
  p [:mutual_rec_dump, e.class, e.message]
end

sh = TimeWithTag.at(5).utc.set_tag(:shared)
loaded = Marshal.load(Marshal.dump([sh, sh]))
p [:shared_link, loaded[0].equal?(loaded[1]), loaded[0].tag]

# Uninitialized Time subclass rejects Time operations and dup
uninit = TimeWithTag.allocate
p [:uninit_meta, uninit.class, uninit.is_a?(Time), uninit.frozen?]
[:getutc, :utc, :year, :to_i, :to_s, :inspect, :hash, :to_a, :dup].each do |m|
  begin
    uninit.public_send(m)
  rescue => e
    p [:uninit_err, m, e.class, e.message]
  end
end
p [:uninit_eq_self, uninit == uninit]
begin
  uninit == Time.at(0)
rescue => e
  p [:uninit_eq_other, e.class, e.message]
end
begin
  Time.at(0) <=> uninit
rescue => e
  p [:uninit_rhs_cmp, e.class, e.message]
end
begin
  uninit.no_such_method
rescue => e
  p [:uninit_nomethod, e.class]
end

# Copy hooks omitting super leave the copy uninitialized; calling initialize_copy on initialized rejects
class NoSuperCopyTime < Time
  def initialize_copy(_other)
  end
end
nsc = NoSuperCopyTime.at(123).utc.dup
begin
  nsc.to_i
rescue => e
  p [:no_super_copy, e.class, e.message]
end

class DupSuperOnlyTime < Time
  attr_reader :flag

  def initialize_dup(_other)
    @flag = :dupped
    super
  end
end
dso = DupSuperOnlyTime.at(123).utc.dup
p [:dup_super_only, dso.flag, dso.to_i]

ic1 = TimeWithTag.at(100).utc
ic2 = TimeWithTag.at(200).utc
begin
  ic1.send(:initialize_copy, ic2)
rescue => e
  p [:recopy_plain, e.class, e.message, ic1.to_i]
end
p [:self_copy_plain, ic1.send(:initialize_copy, ic1).equal?(ic1), ic1.to_i]

ch1 = CopyHookTime.at(100).utc
ch2 = CopyHookTime.at(200).utc
begin
  ch1.send(:initialize_copy, ch2)
rescue => e
  p [:recopy_override, e.class, e.message, ch1.to_i]
end

# Frozen Time subclass rejects ivar writes and removals
ft = TimeWithTag.at(0).utc.set_tag(:before)
ft.freeze
begin
  ft.tag = :after
rescue => e
  p [:frozen_set, e.class, ft.tag]
end
begin
  ft.remove_instance_variable(:@tag)
rescue => e
  p [:frozen_remove, e.class, ft.tag]
end

# Overriding Time.new does not hijack subclass Time#initialize
class << Time
  alias orig_time_new_for_test new
  def new(*, **)
    at(0)
  end
end
begin
  ov = TimeWithTag.allocate
  ov.send(:initialize, 2020, 1, 1, 0, 0, 0, "+00:00")
  p [:override_time_new, ov.year]
ensure
  class << Time
    alias new orig_time_new_for_test
    remove_method :orig_time_new_for_test
  end
end

# Marshal.dump and .at reject uninitialized Time subclasses; initialize_copy requires same class;
# frozen Time subclasses reject utc/gmtime/localtime mutations (except utc when already UTC)
begin
  Marshal.dump(TimeWithTag.allocate)
rescue => e
  p [:dump_uninit, e.class, e.message]
end

class OtherTimeSub < Time; end
[Time.at(3), OtherTimeSub.at(3), 42].each_with_index do |src, idx|
  begin
    TimeWithTag.allocate.send(:initialize_copy, src)
  rescue => e
    p [:copy_wrong_class, idx, e.class, e.message]
  end
end

begin
  TimeWithTag.at(TimeWithTag.allocate)
rescue => e
  p [:sub_at_uninit, e.class, e.message]
end
begin
  Time.at(TimeWithTag.allocate)
rescue => e
  p [:time_at_uninit, e.class, e.message]
end

p [:frz_utc_already, TimeWithTag.at(1).utc.freeze.utc.utc?]
begin
  TimeWithTag.at(1, in: "+02:00").freeze.utc
rescue => e
  p [:frz_utc_local, e.class, e.message]
end
begin
  TimeWithTag.at(1).utc.freeze.localtime(3600)
rescue => e
  p [:frz_localtime, e.class, e.message]
end

# localtime on a frozen Time that is already local answers the receiver
[Time.local(2020), OtherTimeSub.local(2020), OtherTimeSub.at(0)].each do |t|
  t.freeze
  p [:frz_local_noop, t.localtime.equal?(t), t.localtime(nil).equal?(t)]
end
frozen_times = {
  utc: OtherTimeSub.utc(2020),
  fixed: OtherTimeSub.at(0, in: "+01:00"),
  plain_utc: Time.utc(2020),
}
frozen_times.each do |label, t|
  t.freeze
  [[], [nil], ["+02:00"]].each do |args|
    t.localtime(*args)
    p [:frz_localtime_converted, label, args]
  rescue => e
    p [:frz_localtime_err, label, args, e.class, e.message]
  end
end
begin
  OtherTimeSub.local(2020).freeze.localtime("+02:00")
rescue => e
  p [:frz_localtime_offset, e.class]
end

# an uninitialized Time inside a container is rejected when it is hashed
{
  array: -> { [TimeWithTag.allocate].hash },
  nested: -> { [[TimeWithTag.allocate]].hash },
  value: -> { { a: TimeWithTag.allocate }.hash },
  key: -> { { TimeWithTag.allocate => 1 } },
  store: -> { h = {}; h[TimeWithTag.allocate] = 1 },
  lookup: -> { { 1 => 2 }[TimeWithTag.allocate] },
  uniq: -> { [TimeWithTag.allocate, TimeWithTag.allocate].uniq },
}.each do |label, body|
  body.call
  p [:uninit_hashed, label]
rescue => e
  p [:uninit_hash_err, label, e.class, e.message]
end
p [:init_hash, [TimeWithTag.at(5)].hash == [TimeWithTag.at(5)].hash, { TimeWithTag.at(5) => 1 }[TimeWithTag.at(5)]]

# Class.new(Time), with and without a block, and a class assigned later
anon = Class.new(Time) do
  attr_accessor :tag

  def stamp = "#{year}-#{tag}"
  def self.at(*) = super.tap { _1.tag = :at }
end
t = anon.at(0).utc
p [:anon, t.class == anon, anon.superclass, anon.name, t.is_a?(Time), t.stamp, t.to_i]
p [:anon_new, anon.new(2020, 1, 2).then { [_1.class == anon, _1.year, _1.month, _1.day] }]
p [:anon_utc, anon.utc(2021).class == anon, anon.now.class == anon]
p [:anon_getutc, anon.at(1).getutc.class == anon, anon.at(1) == Time.at(1)]

AssignedTime = Class.new(Time)
p [:assigned, AssignedTime.name, AssignedTime.at(5).class, Marshal.load(Marshal.dump(AssignedTime.at(5))).class]
p [:anon_sub, Class.new(AssignedTime).at(6).to_i, Class.new(AssignedTime).ancestors.include?(Time)]
initialized = Class.new(Time) do
  def initialize(year) = super(year, 3, 4)
end
p [:anon_init, initialized.new(2022).month, initialized.new(2022).day]

# frozen instances, undefined hooks, hash and eql? of a subclass
def tr(n); r = yield; puts "#{n}: #{r.inspect}"; rescue StandardError => e; puts "#{n}: #{e.class}: #{e.message.sub(/0x\h+/, "")}"; end
class FzT < Time; end
u = FzT.local(2020).freeze
tr("p t1 localtime") { [u.localtime.equal?(u), u.localtime(nil).equal?(u)] }
tr("p t1 offset") { u.localtime("+00:00") }
tr("p t1 utc recv") { FzT.utc(2020).freeze.localtime }
tr("p t2 nested") { [FzT.allocate].hash; 1 }
fza = FzT.allocate.freeze
tr("p t3 init") { fza.send(:initialize, 2020); fza.to_i }
tr("p t3 after") { fza.to_i }
fzb = FzT.allocate.freeze
tr("p t3 copy") { fzb.send(:initialize_copy, FzT.at(123)); fzb.to_i }
tr("p t3 copy self") { fzb.send(:initialize_copy, fzb); 1 }
class FzU1 < Time; undef_method :initialize_dup; end
class FzU2 < Time; undef_method :initialize_clone; end
class FzU3 < Time; undef_method :initialize_copy; end
tr("p t4 dup") { FzU1.at(0).dup.to_i }
tr("p t4 clone") { FzU2.at(0).clone.to_i }
tr("p t4 copy dup") { FzU3.at(0).dup.to_i }
tr("p t4 copy clone") { FzU3.at(0).clone.to_i }
class FzU4 < Time; undef_method :initialize_copy; def initialize_dup(o); super; end; end
tr("p t4 super") { FzU4.at(0).dup.to_i }
class FzU5 < Time; undef_method :initialize_copy; def initialize_clone(o) = super; end
tr("p t4 super clone") { FzU5.at(0).clone.to_i }
class FzH1 < Time; def hash = "bad"; end
tr("p t5 string") { {FzH1.at(0) => 1}.size }
tr("p t5 uniq") { [FzH1.at(0), FzH1.at(0)].uniq.size }
class FzToI; def to_int = 5; end
class FzH2 < Time; def hash = FzToI.new; def eql?(o) = true; end
tr("p t5 to_int") { h = {FzH2.at(0) => 1}; h[FzH2.at(9)] }
class FzH3 < Time; def hash = 2**80; def eql?(o) = true; end
tr("p t5 big") { {FzH3.at(0) => 1}[FzH3.at(9)] }
class FzH4 < Time; def hash = 1; def eql?(o) = true; end
tr("p t6 alloc") { x = FzH4.allocate; [x.hash, {x => 3}[x]] }
class FzH5 < Time; undef_method :hash; end
tr("p t7 insert") { {FzH5.at(0) => 1}.size }
tr("p t7 direct") { FzH5.at(0).hash; 1 }
class FzH6 < Time; undef_method :hash; def method_missing(n, *a) = n == :hash ? 7 : super; end
tr("p t7 mm") { {FzH6.at(0) => 1}.size }
class FzE < Time; def eql?(o) = true; end
tr("p t8 rat") { [FzE.at(0)].eql?([Rational(1, 2)]) }
tr("p t8 cx") { [FzE.at(0)].eql?([Complex(1, 2)]) }
tr("p t8 direct") { [FzE.at(0).eql?(Rational(1, 2)), FzE.at(0).eql?(1), [FzE.at(0)].eql?([1])] }
class FzQ < Time; def ==(o) = false; end
tr("p t8 ==") { [[FzQ.at(0)].eql?([FzQ.at(0)]), {a: FzQ.at(0)}.eql?({a: FzQ.at(0)}), [FzQ.at(0)].eql?([Time.at(0)]), [FzQ.at(0)].eql?([FzQ.at(1)]), FzQ.at(0).eql?(FzQ.at(0))] }
class FzR < Time; def ==(o) = raise("x"); end
tr("p t8 == raise") { [FzR.at(0)].eql?([FzR.at(0)]) }
tr("p t8 plain") { [[Time.at(0)].eql?([Time.at(0)]), Time.at(0).eql?(Rational(1,2)), [Time.at(0)].eql?([0]), [Time.at(0)].eql?([FzQ.at(0)])] }
$h = nil
class FzD < Time; def eql?(o); $h.delete(:a); super; end; end
tr("p t9 del") { $h = {a: 1, b: FzD.at(0), c: FzD.at(1), d: FzD.at(2)}; [$h.eql?({a: 1, b: FzD.at(0), c: FzD.at(1), d: FzD.at(2)}), $h.size] }
class S1 < Time; def to_s = "<#{super}>"; def inspect = "[#{super}]"; end
class K < Time; def hash = 1; def eql?(o) = true; end
class FzT < Time; end
tr("q key used") { {FzT.allocate => 1}.size }
tr("q aset") { h = {}; h[FzT.allocate] = 1; h.size }
fza = FzT.allocate.freeze
tr("q init") { fza.send(:initialize, 2020); 1 }
tr("q init noarg") { fza.send(:initialize); 1 }
tr("q copy") { fza.send(:initialize_copy, FzT.at(123)); 1 }
tr("q copy self") { fza.send(:initialize_copy, fza); 1 }
tr("q copy other class") { fza.send(:initialize_copy, Time.at(1)); 1 }
fzb = FzT.at(0).freeze
tr("q frozen inited init") { fzb.send(:initialize, 2020); 1 }
tr("q frozen inited copy") { fzb.send(:initialize_copy, FzT.at(1)); 1 }
tr("q frozen uninit bad") { fza.send(:initialize, 1,2,3,4,5,6,7,8,9); 1 }
tr("q frozen localtime") { [FzT.at(0).freeze, FzT.now.freeze, FzT.mktime(2000).freeze, FzT.at(0).localtime.freeze].map { |x| x.localtime.equal?(x) } }
tr("q frozen fixed") { FzT.at(0, in: "+09:00").freeze.localtime }
class FzD < Time; def eql?(o); $h.delete($n.shift) unless $n.empty?; super; end; end
def fz_mk; h = {}; 40.times { |i| h[i] = FzD.at(i) }; h; end
tr("q del many") { $n = []; $h = fz_mk; o = fz_mk; $n = (0..30).to_a; [$h.eql?(o), $h.size] }
tr("q del many ==") { $n = []; $h = fz_mk; o = fz_mk; $n = (0..30).to_a; o[39] = FzD.at(1000); [$h.eql?(o), $h.size] }
class FzT < Time; end
tr("r re-init") { b = FzT.at(0); b.send(:initialize, 2020); b.year }
tr("r re-copy") { b = FzT.at(0); b.send(:initialize_copy, FzT.at(9)); b.to_i }
tr("r fz uninit copy frozen src") { a = FzT.allocate.freeze; a.send(:initialize_copy, FzT.allocate); 1 }
tr("r fz uninit kw") { a = FzT.allocate.freeze; a.send(:initialize, in: "+09:00"); 1 }
class FzH < Time; def hash = 3.9; end
tr("r float hash") { h = {FzH.at(0) => 1}; h.size }
class FzHN < Time; def hash = nil; end
tr("r nil hash") { {FzHN.at(0) => 1}.size }
class FzM < Time; def hash = 1; end
tr("r hash only, eql by instant") { h = {FzM.at(0) => 1}; [h[FzM.at(0)], h[FzM.at(1)]] }
class UE < Time; undef_method :eql?; end
tr("r undef eql") { [UE.at(0)].eql?([UE.at(0)]) }
class FzZ < Time; def ==(o) = true; end
tr("r == true") { [[FzZ.at(0)].eql?([FzZ.at(1)]), [FzZ.at(0)].eql?([1]), {a: FzZ.at(0)}.eql?({a: FzZ.at(1)}), [FzZ.at(0)] == [FzZ.at(1)]] }
tr("r == kinds") { [[FzZ.at(0)].eql?([Rational(0)]), [1].eql?([FzZ.at(0)]), [FzZ.at(0)].include?(5)] }
