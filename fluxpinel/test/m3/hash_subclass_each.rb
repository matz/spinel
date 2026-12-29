# frozen_string_literal: true

class MyH < Hash
  def each(&b)
    return enum_for(:each) unless b
    yield [:x, 1]
    yield [:y, 2]
    self
  end

  def self_count = count
  def self_entries = entries
  def self_map = map { |k, v| [k, v] }
end

h = MyH.new
h[:a] = 10

# Hash's own methods stay on the underlying Hash
p size: h.size, length: h.length, empty: h.empty?, to_a: h.to_a, keys: h.keys, values: h.values
p to_h_plain: h.to_h, to_h_blk: h.to_h { |k, v| [k.to_s, v + 1] }
p compact: h.compact, select_b: h.select { |k, v| v > 1 }, reject_b: h.reject { |k, v| v > 1 }
p include_a: h.include?(:a), include_x: h.include?(:x), member_a: h.member?(:a)
p any_no_blk: h.any?, any_blk: h.any? { |k, v| k == :x }, any_pat: h.any?([:x, 1])
p each_pair: h.each_pair.to_a, each_key: h.each_key.to_a, each_value: h.each_value.to_a

# Enumerable methods inherited from Enumerable call overridden #each
p count: h.count, count_arg: h.count([:x, 1]), count_blk: h.count { |k, v| v == 2 }
p entries: h.entries, first: h.first, take1: h.take(1), drop1: h.drop(1)
p map: h.map { |k, v| [k, v * 10] }, map_enum: h.map.to_a, map_size: h.map.size
p find_all: h.find_all { |k, v| v > 1 }, filter_map: h.filter_map { |k, v| k if v > 1 }
p sort: h.sort, min: h.min, max: h.max, minmax: h.minmax
p all: h.all? { |k, v| v > 0 }, none: h.none? { |k, v| k == :a }, one: h.one? { |k, v| k == :x }
p find: h.find { |k, v| k == :y }, find_index: h.find_index { |k, v| k == :y }
p inject: h.inject(0) { |s, (k, v)| s + v }, sum: h.sum { |k, v| v }
p ewi: h.each_with_index.to_a, ewi_size: h.each_with_index.size
p ewo: h.each_with_object([]) { |pair, a| a << pair }
p ewo_enum: h.each_with_object([]).each { |pair, a| a << pair }, ewo_size: h.each_with_object([]).size
p each_slice: h.each_slice(1).to_a, each_cons: h.each_cons(1).to_a, reverse_each: h.reverse_each.to_a
p tally: h.tally, group_by: h.group_by { |k, v| v.odd? }, partition: h.partition { |k, v| v.odd? }
p flat_map: h.flat_map { |k, v| [k, v] }, sort_by: h.sort_by { |k, v| -v }
p min_by: h.min_by { |k, v| -v }, max_by: h.max_by { |k, v| -v }, minmax_by: h.minmax_by { |k, v| -v }
p drop_while: h.drop_while { |k, v| v < 2 }, take_while: h.take_while { |k, v| v < 2 }
p cycle2: h.cycle(2).to_a, zip: h.zip([10, 20]), uniq: h.uniq, grep: h.grep(Array)
p chunk: h.chunk { |k, v| v.odd? }.to_a, each_entry: h.each_entry.to_a
p to_set: h.to_set.to_a, lazy: h.lazy.map { |k, v| k }.to_a, chain: h.chain([[:z, 3]]).to_a
p self_calls: [h.self_count, h.self_entries, h.self_map]
p unsized: [h.find.size, h.find_index.size, h.take_while.size, h.drop_while.size]

# Singleton #each on a plain Hash
h2 = { a: 10 }
def h2.each
  yield [:p, 9]
  self
end
p singleton: [h2.count, h2.entries, h2.first, h2.map { |x| x }, h2.to_a, h2.size]

# Subclass whose #each yields two arguments (k, v)
class TwoArgH < Hash
  def each
    yield :m, 3
    yield :n, 4
    self
  end
end
h3 = TwoArgH.new
h3[:ignored] = 0
p two_arg: [h3.count, h3.entries, h3.first, h3.map { |k, v| [k, v] }]
p two_arg_stream: [
  h3.flat_map { |k, v| [k, v] },
  h3.flat_map { |x| [x] },
  h3.group_by { |k, v| v.odd? },
  h3.drop_while { |k, v| v < 4 },
]

# Streaming break stops custom #each early on plain Hash singleton #each and Hash subclass #each
class BoomH < Hash
  def each
    yield [:x, 1]
    raise "iteration continued"
  end
end

h_boom_plain = { a: 1 }
def h_boom_plain.each
  yield [:x, 1]
  raise "iteration continued"
end

h_boom_sub = BoomH.new
h_boom_sub[:a] = 1

[h_boom_plain, h_boom_sub].each_with_index do |hb, idx|
  p [
    :break_stop, idx,
    hb.flat_map { |_x| break :done },
    hb.collect_concat { |_x| break :done },
    hb.group_by { |_x| break :done },
    hb.drop_while { |_x| break :done },
    hb.min_by { |_x| break :done },
    hb.max_by { |_x| break :done },
    hb.minmax_by { |_x| break :done },
    hb.min_by(2) { |_x| break :done },
    hb.max_by(2) { |_x| break :done },
    hb.each_slice(1) { |_x| break :done },
    hb.each_cons(1) { |_x| break :done },
  ]
end

# min_by / max_by / minmax_by empty, ties, n == 0, n < 0, and n > 0
class EmptyEachH < Hash
  def each = self
end
he = EmptyEachH.new
p empty_minmax_by: [
  he.min_by { |x| x },
  he.max_by { |x| x },
  he.minmax_by { |x| x },
  he.min_by(2) { |x| x },
  he.max_by(2) { |x| x },
]
p min_max_by_zero: [h_boom_sub.min_by(0) { |x| x }, h_boom_sub.max_by(0) { |x| x }]
[-> { h_boom_sub.min_by(-1) { |x| x } }, -> { h_boom_sub.max_by(-1) { |x| x } }].each do |fn|
  fn.call
rescue ArgumentError => e
  puts "min_max_neg: #{e.class}: #{e.message}"
end

class TieH < Hash
  def each
    yield [:a, 2]
    yield [:b, 1]
    yield [:c, 2]
    yield [:d, 1]
    self
  end
end
htie = TieH.new
p tie_minmax_by: [
  htie.min_by { |_k, v| v },
  htie.max_by { |_k, v| v },
  htie.minmax_by { |_k, v| v },
]

# entries(*args) forwards arguments to overridden #each while to_a stays native Hash
class ArgEntriesH < Hash
  def each(tag = :none, n = 1)
    return enum_for(:each, tag, n) unless block_given?
    n.times { |i| yield [tag, i] }
    self
  end
end
hae = ArgEntriesH.new
hae[:native] = 99
p entries_args: [hae.entries(:selected, 2), hae.entries, hae.to_a]

# 0-arg yield preserved in group_by, drop_while, min_by, max_by, minmax_by
class ZeroYieldH < Hash
  def each
    yield
    self
  end
end
hz = ZeroYieldH.new
p zero_yield: [
  hz.group_by { |*a| a },
  hz.drop_while { |*a| a.empty? },
  hz.min_by { |*a| a.size },
  hz.max_by { |*a| a.size },
  hz.minmax_by { |*a| a.size },
  hz.min_by(2) { |*a| a.size },
  hz.max_by(2) { |*a| a.size },
]

# cycle(count).size converts count via to_int before reading receiver size
class MutCount
  def initialize(target) = @target = target
  def to_int
    @target[:b] = 2
    2
  end
end
class BoomCount
  def to_int = raise TypeError, "count boom"
end
class SizeOrderH < Hash
  attr_reader :size_calls
  def initialize
    super
    @size_calls = 0
  end
  def size
    @size_calls += 1
    super
  end
  def each
    yield [:x, 1]
    self
  end
end
hso = SizeOrderH.new
hso[:a] = 1
p cycle_order_mut: [hso.cycle(MutCount.new(hso)).size, hso.size_calls]
begin
  hso.cycle(BoomCount.new).size
rescue TypeError => e
  p cycle_order_err: [e.message, hso.size_calls]
end

# Deferred Enumerator creation does not invoke #inspect on arguments eagerly
class BadInspect
  def inspect = raise "inspect called"
end
bi = BadInspect.new
e_bi_cyc = hso.cycle(bi)
e_bi_ewi = hso.each_with_index(bi)
e_bi_fnd = hso.find(bi)
p lazy_inspect_created: [e_bi_cyc.class, e_bi_ewi.class, e_bi_fnd.class]
[e_bi_cyc, e_bi_ewi, e_bi_fnd].each do |en|
  en.inspect
rescue RuntimeError => e
  puts "lazy_inspect_err: #{e.message}"
end
p kw_enum_inspect: [hso.to_enum(:each, 1, a: 2).inspect, hso.to_enum(:each, a: 2).inspect]

# each_slice clamps width to receiver size (when 0 < size < n); each_cons skips each when 0 <= size < n
class SizeClampH < Hash
  attr_reader :each_calls
  def initialize
    super
    @each_calls = 0
  end
  def each
    @each_calls += 1
    yield [:x, 1]
    yield [:y, 2]
    yield [:z, 3]
    self
  end
end
hsc1 = SizeClampH.new
hsc1[:only] = 1
sl_c1 = []
r_sl_c1 = hsc1.each_slice(2) { |c| sl_c1 << c }
cn_c1 = []
r_cn_c1 = hsc1.each_cons(2) { |c| cn_c1 << c }
p size_clamp_1: [sl_c1, r_sl_c1.equal?(hsc1), cn_c1, r_cn_c1.equal?(hsc1), hsc1.each_calls]

hsc0 = SizeClampH.new
cn_c0 = []
r_cn_c0 = hsc0.each_cons(2) { |c| cn_c0 << c }
p size_clamp_0_cons: [cn_c0, r_cn_c0.equal?(hsc0), hsc0.each_calls]

# Streaming each_slice / each_cons return value, partial final slice, and flat_map to_ary
class ThreeH < Hash
  def each
    yield [:a, 1]
    yield [:b, 2]
    yield [:c, 3]
    :from_each
  end
end
class AryLike
  def initialize(v) = @v = v
  def to_ary = [@v, -@v]
end
h_three = ThreeH.new
h_three[:k1] = 1; h_three[:k2] = 2; h_three[:k3] = 3
sl = []
r_sl = h_three.each_slice(2) { |c| sl << c }
cn = []
r_cn = h_three.each_cons(2) { |c| cn << c }
p slice_stream: [sl, r_sl.equal?(h_three), cn, r_cn.equal?(h_three)]
p flat_map_to_ary: h_three.flat_map { |_k, v| v == 2 ? AryLike.new(v) : v }
p distinct_min_max_by_n: [
  h_three.min_by(2) { |_k, v| -v },
  h_three.max_by(2) { |_k, v| -v },
  h_three.min_by(5) { |_k, v| v },
  h_three.max_by(5) { |_k, v| v },
]

# Deferred blockless argument-taking Enumerators and method-specific sizing
class TrackH < Hash
  attr_reader :calls
  def initialize
    super
    @calls = []
  end
  def each(*a, &b)
    return enum_for(:each, *a) unless b
    @calls << a
    yield [:x, 1]
    yield [:y, 2]
    yield [:z, 3]
    self
  end
end

ht = TrackH.new
ht[:a] = 10; ht[:b] = 20; ht[:c] = 30; ht[:d] = 40; ht[:e] = 50
# Underlying size is 5 while #each yields 3 pairs
enums = {
  ewo: ht.each_with_object([]),
  slice2: ht.each_slice(2),
  slice3: ht.each_slice(3),
  slice6: ht.each_slice(6),
  cons2: ht.each_cons(2),
  cons5: ht.each_cons(5),
  cons6: ht.each_cons(6),
  cyc: ht.cycle,
  cyc_nil: ht.cycle(nil),
  cyc0: ht.cycle(0),
  cyc2: ht.cycle(2),
  cyc_neg: ht.cycle(-1),
  cyc_flt: ht.cycle(2.7),
  ewi: ht.each_with_index(:p1, :p2),
  ee: ht.each_entry(:p3),
  rev: ht.reverse_each(:p4),
  find_fb: ht.find(-> { :fb }),
  detect_fb: ht.detect(-> { :fb2 }),
  min_by1: ht.min_by(1),
  max_by1: ht.max_by(1),
}
p calls_before_consume: ht.calls
p enum_sizes: enums.transform_values(&:size)
p calls_after_size: ht.calls

# Empty Hash subclass sizing for cycle / each_slice / each_cons / each_with_object
ht0 = TrackH.new
p empty_sizes: [
  ht0.each_with_object([]).size,
  ht0.each_slice(2).size,
  ht0.each_cons(2).size,
  ht0.cycle.size,
  ht0.cycle(nil).size,
  ht0.cycle(0).size,
  ht0.cycle(2).size,
  ht0.cycle(-1).size,
]

# Consuming the deferred Enumerators forwards arguments and runs #each
p consume_deferred: [
  enums[:slice2].to_a,
  enums[:cons2].to_a,
  enums[:cyc2].to_a,
  enums[:ewi].to_a,
  enums[:ee].to_a,
  enums[:rev].to_a,
  enums[:find_fb].each { false },
  enums[:detect_fb].each { |_k, v| v == 2 },
]
p calls_after_consume: ht.calls

# Custom #size returning nil, Infinity and Bignum
class CustomSizeH < Hash
  attr_accessor :sz
  def size = @sz
  def each
    yield [:x, 1]
    self
  end
end
hc = CustomSizeH.new
[nil, Float::INFINITY, 1 << 70].each do |sz|
  hc.sz = sz
  p [
    :custom_size, sz,
    hc.each_with_object([]).size,
    hc.each_slice(2).size,
    hc.each_cons(2).size,
    hc.cycle.size,
    hc.cycle(0).size,
    hc.cycle(2).size,
    hc.cycle(-1).size,
  ]
end

# Plain Hash with singleton #each also defers and sizes blockless calls
hs = { a: 1, b: 2, c: 3, d: 4, e: 5 }
hs_called = 0
hs.define_singleton_method(:each) do |*a, &b|
  return enum_for(:each, *a) unless b
  hs_called += 1
  b.call([:q, 7])
  self
end
hs_e = [hs.each_with_object([]), hs.each_slice(2), hs.each_cons(2), hs.cycle(2), hs.cycle, hs.find(-> { :fb })]
p singleton_deferred: [hs_called, hs_e.map(&:size)]
p singleton_consume: [hs_e[1].to_a, hs_e[3].to_a, hs_e[5].each { false }, hs_called]

# Argument validation on blockless calls (cycle validates on size/consumption)
[
  -> { ht.each_slice(0) },
  -> { ht.each_cons(-1) },
  -> { ht.cycle("bad").size },
  -> { ht.cycle("bad").to_a },
  -> { ht.cycle(1, 2) },
  -> { ht.find(1, 2) },
  -> { ht.flat_map(1) },
  -> { ht.group_by(1) },
].each do |fn|
  fn.call
rescue ArgumentError, TypeError, RangeError => e
  puts "#{e.class}: #{e.message}"
end
