# A blockless map!, collect!, select!, filter!, reject!, keep_if, delete_if
# or sort_by! on a boxed Array or Hash, followed by with_index { },
# with_index(n) { }, each { } or size, makes an Enumerator over the receiver,
# whose with_index { } and each { } change the receiver as the block form does

class Shut
  def map! = :shut
  def select! = :shut
end

def pick(a, i) = a[i]
def ary = pick([[3, 1, 2, 1], Shut.new], 0)

def t(label)
  p [label, yield]
rescue NoMethodError => e
  p [label, e.message]
end

a = ary; t(:map!) { [a.map!.with_index { |v, i| v * i }, a] }
a = ary; t(:collect!) { [a.collect!.with_index(1) { |v, i| v + i }, a] }
a = ary; t(:select!) { [a.select!.with_index { |v, i| i.even? }, a] }
a = ary; t(:filter!) { [a.filter!.with_index { |v, i| true }, a] }
a = ary; t(:reject!) { [a.reject!.with_index { |v, i| v == 1 }, a] }
a = ary; t(:keep_if) { [a.keep_if.with_index { |v, i| v > 1 }, a] }
a = ary; t(:delete_if) { [a.delete_if.with_index { |v, i| v > 1 }, a] }
a = ary; t(:sort_by!) { [a.sort_by!.with_index { |v, i| [-v, i] }, a] }
a = ary; t(:each) { [a.select!.each { |v| v > 1 }, a] }
a = ary; t(:size) { [a.map!.size, a.delete_if.size, a] }
t(:shut) { pick([[1], Shut.new], 1).map! }

h = pick([{ a: 1, b: 2, c: 3 }, Shut.new], 0)
t(:hash_select!) { [h.select!.with_index { |(k, v), i| v > 1 }, h] }
h = pick([{ a: 1, b: 2 }, Shut.new], 0)
t(:hash_reject!) { [h.reject!.with_index { |(k, v), i| false }, h] }
t(:hash_map!) { pick([{ a: 1 }, Shut.new], 0).map! }
t(:hash_map_each) { pick([{ a: 1 }, Shut.new], 0).map!.each { |kv| kv } }
t(:hash_collect_each) { pick([{ a: 1 }, Shut.new], 0).collect!.each { |kv| kv } }
t(:string) { pick(["s", Shut.new], 0).select! }

# in statement position the block's values change the receiver too
a = ary; a.map!.with_index { |v, i| v * 10 }; p a
a = ary; a.select!.with_index { |v, i| v > 1 }; p a
a = ary
begin
  a.reject!.with_index { |v, i| i.odd? }
rescue NoMethodError
end
p a

# a frozen receiver raises before the block runs
f = pick([[1].freeze, Shut.new], 0)
begin
  f.map!.with_index { |v, i| p :ran }
  p :after
rescue FrozenError => e
  p e.class
end
begin
  p f.select!.with_index { |v, i| p :ran }
rescue FrozenError => e
  p e.class
end

# values of another kind than the elements
p pick([[1, 2, 3], nil], 0).map!.with_index { |v, i| [v, i] }
b = pick([[1, 2], nil], 0)
b.collect!.with_index { |v, i| "#{v}:#{i}" }
p b

# nil offset starts at 0
a = ary; t(:nil_off) { [a.map!.with_index(nil) { |v, i| v + i }, a] }
a = ary; off = pick([nil, 1], 0); t(:nil_off_rt) { [a.map!.with_index(off) { |v, i| v + i }, a] }
