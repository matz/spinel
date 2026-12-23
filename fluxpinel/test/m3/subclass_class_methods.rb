def t; p yield; rescue Exception => e; puts "#{e.class}: #{e.message}"; end

# class methods of a Time or exception subclass answer an instance of the subclass
class T < Time
  def label = "T#{year}"
  def to_s = "<" + super + ">"
end
class MyErr < StandardError; end
class E2 < MyErr; def initialize(m = "dflt"); super; end; end

t { [T.now.class, T.at(0).class, T.mktime(2020, 1, 2).class, T.local(2020, 1, 2).class] }
t { [T.utc(2020, 1, 2).class, T.gm(2020, 1, 2).class, T.new(2020, 1, 2).class, T.new.class] }
t { T.utc(2020, 1, 2, 3, 4, 5).label }
t { T.utc(2020, 1, 2, 3, 4, 5).to_s }
t { T.at(0).utc.class }
t { x = T.at(0); x.utc.equal?(x) }
t { [T.at(5) <=> T.at(3), T.at(5) - T.at(3), T.at(5) > T.at(3), T.at(5) == T.at(5)] }
t { (T.at(5) + 1).class }
t { [T.at(0).is_a?(Time), T.at(0).kind_of?(T), T.at(0).instance_of?(Time), T.ancestors.first(2)] }
t { T.at(0).utc.strftime("%Y-%m-%d") }
t { T.at(0).instance_variables }
t { T.utc(2000, 1, 1).year }
t { MyErr.exception.class }
t { MyErr.exception("boom").message }
t { E2.exception.message }
t { E2.exception("x").class }
t { StandardError.exception("a").message }
t { MyErr.exception("w").is_a?(StandardError) }

# a plain Time and an instance of the subclass compare, sort and subtract; getutc and its kin keep the class
x = T.at(0).utc
y = Time.at(0).utc
t { [y == x, y <=> x, x == y, x <=> y, y.eql?(x), x.eql?(y)] }
t { [x.getutc.class, x.getgm.class, x.getlocal.class, x.localtime.class, x.gmtime.class, x.dup.class] }
t { [x.round.class, x.floor.class, x.ceil.class, (x + 1).class, (x - 1).class, (x - y), (y - x)] }
t { [[y, x].sort.map(&:class), [x, y].sort.map(&:class), [x, y].max.class, [y, x].min.class, [x, y].minmax.map(&:class)] }
t { [y < x, y.between?(x, x), Time.at(x).class, T.at(x).class, Time.utc(2000) <=> T.utc(2000)] }
t { y + x }

# an instance of the subclass and a Time are the same Hash key, and Time.at takes an instance only alone
t { h = {x => 1}; [h[y], h[x], h.key?(y), h.keys.first.class] }
t { g = {y => 2}; [g[x], g.key?(x)] }
t { [[x, y].uniq.size, ([x] & [y]).size] }
t { Time.at(y, 5, :usec) }
t { Time.at(x, 5, :usec) }

# an arbitrary object that claims eql? and the hash of a Time is no stand-in for it
class Any; def eql?(o) = true; def hash = Time.at(0).hash; def ==(o) = true; end
any = Any.new
tm = Time.at(0)
t { [tm.eql?(any), {tm => 1}[any], {any => 2}[tm], [tm, any].uniq.size] }

# a subclass's own eql? and hash, or an undefined eql?, come before the Time's
class TE < Time
  def eql?(o) = true
  def hash = 1
end
class TU < Time
  undef_method :eql?
end
te = TE.new(2000)
t { [{te => 1}[TE.new(2001)], {te => 1}.key?(TE.new(2001)), [te, TE.new(2001)].uniq.size] }
t { {TU.new(2000) => 1}[TU.new(2000)] }

# the reviewed corners: typed Arrays, a subclass's own <=>, operands, keyword Hash, clamp bounds, frozen instances
class T < Time; end
class TC < Time
  def <=>(o) = o.to_i <=> to_i
end
t { "a b".split.then { |a| a.sort } }
t { %w[b a c].sort }
t { %w[b a c].min }
t { %w[b a c].minmax }
t { s = "x y z".split(" "); [s.sort, s.max] }
t { [TC.at(1), TC.at(2)].sort.map(&:to_i) }
t { [TC.at(1), TC.at(2)].min.to_i }
t { [TC.at(1), TC.at(2)].max.to_i }
t { [TC.at(1), TC.at(2)].minmax.map(&:to_i) }
t { [Time.at(0), T.at(1), T.at(2)].sort.map(&:to_i) }
t { [Time.at(0), T.at(3), T.at(2)].min.to_i }
t { [T.at(5), Time.at(3), T.at(4)].minmax.map(&:to_i) }
t { Time.at(T.at(5), in: "+00:00").to_i }
t { Time.at(T.at(5), in: "+00:00").utc_offset }
t { Time.at(T.at(5), 5, :usec) }
t { x = T.at(0); lo = T.at(2); hi = T.at(3); [x.clamp(lo, hi).equal?(lo), x.clamp(lo, hi).class] }
t { x = T.at(9); lo = T.at(2); hi = T.at(3); x.clamp(lo, hi).equal?(hi) }
t { x = Time.at(0); lo = T.at(2); hi = T.at(3); x.clamp(lo, hi).equal?(lo) }
t { x = Time.at(5); lo = T.at(2); hi = T.at(9); x.clamp(lo, hi).equal?(x) }
t { x = T.at(0).utc; x.freeze; x.localtime("+03:00") }
t { x = T.at(0); x.freeze; x.utc }
t { x = T.at(0); x.freeze; x.gmtime }
t { x = T.at(0).utc; x.freeze; [x.getlocal("+03:00").class, x.getutc.class, x.utc?] }
%i[min max].each do |m|
  begin
    [T.at(0), Object.new, Object.new].send(m)
  rescue ArgumentError
    puts "AE #{m}"
  end
end

# the counted min and max, and the zone changes of a frozen instance that change nothing
a = T.at(3)
b = T.at(1)
c = T.at(2)
t { [a, b].min(2).map(&:to_i) }
t { [a, b, c].max(2).map(&:to_i) }
t { [a, b, c].min(2).map(&:to_i) }
t { [a, b, c].min(0) }
t { [a, b, c].max(5).map(&:to_i) }
t { [Time.at(5), a, b].min(2).map(&:to_i) }
t { T.at(1).freeze.localtime.class }
t { T.at(1).utc.freeze.utc.class }
t { T.at(1).utc.freeze.gmtime.class }
t { T.at(1).utc.freeze.localtime("+01:00") }
t { T.at(1).freeze.utc }
t { Time.at(1).utc.freeze.utc.class }
t { Time.at(1).freeze.localtime.class }
t { o = T.at(1).localtime("+01:00").freeze; o.localtime("+01:00") }
t { o = T.at(1).localtime("+01:00").freeze; o.localtime(3600) }
t { o = T.at(1).localtime("+01:00").freeze; o.localtime }
