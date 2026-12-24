# A boxed Integer's, Float's or Range's times, downto and step given `&pr`:
# the block runs, as a written one does, and so does a Struct's or a Data's
# to_h. zip of a boxed Range, and zip by a splat on a Hash, a Range or a
# Struct. A boxed Symbol's [] by a String, and a Symbol literal compared
# with a boxed one read in a block.
def t
  yield
rescue Exception => e
  puts "#{e.class}: #{e.message}"
end
pr = proc { |v| print v, " " }
t { p [3, "s"][0].times(&pr) }
t { p [12, "s"][0].downto(10, &pr) }
t { p [12, "s"][0].step(20, 4, &pr) }
t { p [1.0, "s"][0].step(2.0, 0.5, &pr) }
t { p [(1..6), 1][0].step(2, &pr) }
t { p 3.times(&pr) }
def tm(n, &b) = n.times(&b)
t { p tm([2, "s"][0]) { |i| print i } }
t { p tm([2, "s"][0]).to_a }

r = [(1..3), 1][0]
t { p r.zip(r) }
t { p (1..3).zip(r) }
t { p [7, 8].zip(r) }
aa = [[4, 5, 6]]
t { p r.zip(*aa) }
t { p [{a: 1, b: 2}, 1][0].zip(*aa) }
t { p({a: 1, b: 2}.zip(*aa)) }
t { p [Struct.new(:a, :b).new(1, 2), 1][0].zip(*aa) }

y = [:hello, 1][0]
t { p y["ll"] }
t { p y["z"] }
t { p y[/l+/] }
[:hello, 1].each_with_index do |s, k|
  next if k == 1
  t { p :abc < s }
  t { p :abc >= s }
  t { p :abc <=> s }
  t { p :abc.between?(:a, s) }
end

# a Struct's and a Data's to_h given `&pr`, typed or boxed
Pt = Struct.new(:a, :b)
Dt = Data.define(:a, :b)
pp2 = proc { |k, v| [v, k] }
st = Pt.new(1, 2)
dt = Dt.new(a: 1, b: 2)
t { p st.to_h(&pp2) }
t { p [st, 1][0].to_h(&pp2) }
t { p [st, 1][0].send(:to_h) { |k, v| [v, k] } }
t { p dt.to_h(&pp2) }
t { p [dt, 1][0].to_h(&pp2) }
def th(s, &b) = s.to_h(&b)
t { p th(st) { |k, v| [k.to_s, v] } }
t { p th(st) }
