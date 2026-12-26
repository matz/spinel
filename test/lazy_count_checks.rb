# A lazy chain's take, drop and first raise ArgumentError for a negative
# count, and a nil with_index offset counts from 0, as in CRuby. The counts
# come boxed from an Array read, so their type is known only at run time.
def t
  p yield
rescue ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end

c = [-1, nil][0]
z = [0, 1][0]
s = ["1", 3][0]
d = [nil, 1][0]

t { (1..10).lazy.map { |x| x * 2 }.take(c).to_a }
t { (1..10).lazy.map { |x| x * 2 }.drop(c).first(2) }
t { (1..10).lazy.select(&:even?).first(c) }
t { [1, 2, 3].lazy.take(c).to_a }
t { [1, 2, 3].lazy.map { |x| x * 2 }.first(c) }
t { (1..10).lazy.take(-1).to_a }
t { (1..10).lazy.first(-2) }
t { (1..10).lazy.drop(-3).first(2) }
t { (1..4).lazy.take(c).drop(c).to_a }
t { (1..10).lazy.take(z).to_a }
t { (1..10).lazy.first(z) }
t { (1..10).lazy.select(&:odd?).drop(z).take(2).to_a }

t { (1..10).lazy.with_index(nil).first(2) }
t { (1..10).lazy.with_index(d).first(2) }
t { (1..10).lazy.with_index(s).first(2) }
t { (1..10).lazy.with_index(-3).first(2) }
t { (1..3).lazy.with_index(d).map { |x, i| x * i }.to_a }

# The source runs before a count is checked, as in CRuby
def lc_lo; puts "lo"; 1; end
def lc_hi; puts "hi"; 5; end
begin; (lc_lo..lc_hi).lazy.take(-1).to_a; rescue ArgumentError => e; p e.message; end
begin; (lc_lo..).lazy.first(-1); rescue ArgumentError => e; p e.message; end
begin; (lc_lo...lc_hi).lazy.drop(-1).first(1); rescue ArgumentError => e; p e.message; end
lc_g = Enumerator.new { |y| puts "gen"; y << 1 }
begin; (puts("enum"); lc_g).lazy.take(-1).to_a; rescue ArgumentError => e; p e.message; end
lc_s = ["a", "b"]
begin; (puts("arr"); lc_s).lazy.drop(-1).to_a; rescue ArgumentError => e; p e.message; end
def lc_n; puts "n"; 2; end
p (lc_lo..lc_hi).lazy.map { |x| x * 2 }.first(lc_n)

# A count that changes the source: the walk reads the source after the counts
lc_b = ["a", "b"]; p lc_b.lazy.map { |x| x * 2 }.take((lc_b << "c"; 5)).to_a
lc_c = ["a", "b"]; p lc_c.lazy.drop((lc_c.clear; 0)).first(5)
lc_h = {a: 1}; p lc_h.lazy.take((lc_h[:b] = 2; 5)).to_a
lc_st = Struct.new(:a, :b).new(1, 2); p lc_st.lazy.first((lc_st.b = 9; 5))
lc_q = [1, 2.5]; p lc_q.lazy.map { |x| x }.take((lc_q << 7; 5)).to_a
lc_x = 3; p (1..lc_x).lazy.first((lc_x = 1; 5))
# The stages read their counts in chain order, and a negative one stops the reads
def lc_c2(x); puts "c#{x.inspect}"; x; end
begin; (1..5).lazy.take(lc_c2(-1)).first(lc_c2(2)); rescue ArgumentError => e; p e.message; end
begin; (1..5).lazy.drop(lc_c2(-1)).take(lc_c2(nil)).to_a; rescue ArgumentError => e; p e.message; end
p (1..9).lazy.take(lc_c2(4)).drop(lc_c2(1)).to_a
# A Hash or Struct source made by a call runs before the counts too
LcS = Struct.new(:a, :b)
begin; LcS.new((puts "mk"; 1)).lazy.first(-1); rescue ArgumentError => e; p e.message; end
def lc_mh; puts "mh"; {a: 1}; end
begin; lc_mh.lazy.take(lc_c2(-1)).to_a; rescue ArgumentError => e; p e.message; end
p lc_mh.lazy.take(lc_c2(1)).to_a
lc_h2 = {a: 1}; p lc_h2.lazy.take((lc_h2 = {z: 9}; 5)).to_a
lc_s2 = LcS.new(1, 2); p lc_s2.lazy.map { |x| x * 2 }.first((lc_s2 = LcS.new(7, 8); 5))
lc_a2 = [1, 2]; p lc_a2.lazy.take((lc_a2 = [9, 9]; 5)).to_a
