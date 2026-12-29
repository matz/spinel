class Other
  def transform_keys(*args, &b)
    [:other_tk, args, !b.nil?]
  end

  def transform_keys!(*args, &b)
    [:other_tkb, args, !b.nil?]
  end
end

class Plain
end

class MapLike
  def initialize(h)
    @h = h
  end

  def to_hash
    @h
  end
end

def box(v)
  [v, Other.new][ARGV.size]
end

def dyn(arr)
  [arr, []][ARGV.size]
end

def fwd_tk(x, args, &b)
  x.transform_keys(*args, &b)
end

def fwd_tkb(x, args, &b)
  x.transform_keys!(*args, &b)
end

def rt_tk(x, args, blk)
  x.transform_keys(*args, &blk)
end

def rt_tkb(x, args, blk)
  x.transform_keys!(*args, &blk)
end

a1 = dyn([{ a: :x }])
p box({ a: 1, b: 2 }).transform_keys(*a1) { |k| :z }
h1 = { a: 1, b: 2 }
r1 = box(h1).transform_keys!(*a1) { |k| :z }
p [r1, r1.equal?(h1)]

p box({ a: 1, b: 2 }).transform_keys(*a1)
h2 = { a: 1, b: 2 }
r2 = box(h2).transform_keys!(*a1)
p [r2, r2.equal?(h2)]

p box({ a: 1, b: 2 }).transform_keys(*dyn([]), a: :x)
h2k = { a: 1, b: 2 }
r2k = box(h2k).transform_keys!(*dyn([]), a: :x)
p [r2k, r2k.equal?(h2k)]
p box({ a: 1, b: 2 }).transform_keys(*dyn([]), a: :x) { |k| :z }
h2kb = { a: 1, b: 2 }
r2kb = box(h2kb).transform_keys!(*dyn([]), a: :x) { |k| :z }
p [r2kb, r2kb.equal?(h2kb)]

p box({ a: 1, b: 2 }).transform_keys({ a: :x }) { |k| :z }
p box({ a: 1, b: 2 }).transform_keys(a: :x) { |k| :z }
h2b = { a: 1, b: 2 }
r2b = box(h2b).transform_keys!({ a: :x })
p [r2b, r2b.equal?(h2b)]
h2c = { a: 1, b: 2 }
r2c = box(h2c).transform_keys!(a: :x) { |k| :z }
p [r2c, r2c.equal?(h2c)]

p fwd_tk(box({ a: 1, b: 2 }), dyn([{ a: :x }])) { |k| :"f_#{k}" }
p fwd_tk(box({ a: 1, b: 2 }), dyn([{ a: :x }]))
h3 = { a: 1, b: 2 }
p fwd_tkb(box(h3), dyn([{ a: :x }])) { |k| :"f_#{k}" }
h4 = { a: 1, b: 2 }
p fwd_tkb(box(h4), dyn([{ a: :x }]))

a0 = dyn([])
p box({ a: 1, b: 2 }).transform_keys(*a0) { |k| :"e_#{k}" }
e1 = box({ a: 1, b: 2 }).transform_keys(*a0)
p [e1.class, e1.each { |k| :"e_#{k}" }]
h5 = { a: 1, b: 2 }
p box(h5).transform_keys!(*a0) { |k| :"e_#{k}" }
h6 = { a: 1, b: 2 }
e2 = box(h6).transform_keys!(*a0)
p [e2.class, e2.each { |k| :"e_#{k}" }, h6]

pr = ->(k) { :"p_#{k}" }
[nil, pr].each do |blk|
  x = [{ a: 1, b: 2 }, Other.new][ARGV.size]
  p rt_tk(x, [{ a: :x }], blk)
  r = rt_tk(x, [], blk)
  p r.is_a?(Enumerator) ? [Enumerator, r.each { |k| :"e_#{k}" }] : r

  hb = { a: 1, b: 2 }
  xb = [hb, Other.new][ARGV.size]
  p rt_tkb(xb, [{ a: :x }], blk)

  hb2 = { a: 1, b: 2 }
  xb2 = [hb2, Other.new][ARGV.size]
  rb2 = rt_tkb(xb2, [], blk)
  p rb2.is_a?(Enumerator) ? [Enumerator, rb2.each { |k| :"e_#{k}" }, hb2] : rb2
end

h7 = { a: 1, b: 2, c: 3 }
p box(h7).transform_keys!(*dyn([{ a: :b, b: :c }])) { |k| :d }

p box({ a: 1, b: 2 }).transform_keys(*dyn([MapLike.new({ a: :x })]))
h8 = { a: 1, b: 2 }
p box(h8).transform_keys!(*dyn([MapLike.new({ a: :x })]))

h9 = { a: 1, b: 2 }
p box(h9).transform_keys!(*dyn([{ a: "str" }])) { |k| "z_#{k}" }

h10 = { a: 1, b: 2 }
e10 = box(h10).transform_keys!
r10 = e10.with_index { |k, i| "#{k}_#{i}" }
p [r10, r10.equal?(h10)]

h11 = { a: 1, b: 2, c: 3 }
e11 = box(h11).transform_keys!
r11 = e11.with_index { |k, i| [:b, :c, :a][i] }
p [r11, r11.equal?(h11)]

h12 = { a: 1, b: 2 }
e12 = box(h12).transform_keys!
r12 = e12.with_index { |k, i| :x }
p [r12, r12.equal?(h12)]

h13 = { a: 1, b: 2 }
e13 = box(h13).transform_keys!(*a0)
r13 = e13.with_index(10) { |k, i| :"#{k}_#{i}" }
p [r13, r13.equal?(h13)]

h14 = { a: 1, b: 2 }
e14 = box(h14).transform_values!
r14 = e14.with_index { |v, i| v * 10 + i }
p [r14, r14.equal?(h14)]

[
  { a: 1 }.freeze,
  {}.freeze,
].each_with_index do |hf, idx|
  ran = false
  begin
    box(hf).transform_keys!.with_index { |k, i| ran = true; k.to_s }
    p [:frozen_wi, idx, :ok, ran]
  rescue FrozenError => e
    p [:frozen_wi, idx, e.class, ran]
  end
end

o = [Other.new, { a: 1 }][ARGV.size]
p o.transform_keys(*a1) { |k| :z }
p o.transform_keys(*a1)
p o.transform_keys!(*a1) { |k| :z }
p o.transform_keys!(*a1)
p o.transform_keys({ a: :x }) { |k| :z }
p o.transform_keys!({ a: :x }) { |k| :z }

a2 = dyn([{ a: :x }, { b: :y }])
abad = dyn([123])
[
  -> { box({ a: 1 }).transform_keys(*[{ a: :x }, { b: :y }]) },
  -> { box({ a: 1 }).transform_keys(*a2) },
  -> { box({ a: 1 }).transform_keys(*a2) { |k| k } },
  -> { box({ a: 1 }).transform_keys(*dyn([{ b: :y }]), a: :x) },
  -> { box({ a: 1 }).transform_keys!(*dyn([{ b: :y }]), a: :x) },
  -> { box({ a: 1 }).transform_keys!(*[{ a: :x }, { b: :y }]) },
  -> { box({ a: 1 }).transform_keys!(*a2) },
  -> { box({ a: 1 }).transform_keys!(*a2) { |k| k } },
  -> { box({ a: 1 }).transform_keys(*abad) },
  -> { box({ a: 1 }).transform_keys(*abad) { |k| k } },
  -> { box({ a: 1 }).transform_keys!(*abad) },
  -> { box({ a: 1 }).transform_keys!(*abad) { |k| k } },
  -> { box({ a: 1 }.freeze).transform_keys!(*abad) },
  -> { box({ a: 1 }.freeze).transform_keys!(*a1) },
  -> { box({ a: 1 }.freeze).transform_keys!(*a1) { |k| k } },
  -> { [Plain.new, { a: 1 }][ARGV.size].transform_keys(*a1) },
  -> { [Plain.new, { a: 1 }][ARGV.size].transform_keys!(*a1) },
  -> { [Plain.new, { a: 1 }][ARGV.size].transform_keys(*a2) },
  -> { [Plain.new, { a: 1 }][ARGV.size].transform_keys!(*a2) },
].each_with_index do |fn, i|
  begin
    fn.call
    p [i, :ok]
  rescue StandardError => e
    p [i, e.class]
  end
end
