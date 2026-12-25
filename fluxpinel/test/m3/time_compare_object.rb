# Time compared with an object that has its own <=>, and with a <=> that the program gives to Time
class W; attr_reader :t; def initialize(t) = @t = t; def <=>(o) = (o.is_a?(Time) ? t <=> o : nil); end
t = Time.at(10); w = W.new(Time.at(10)); l = W.new(Time.at(20))
p t <=> w, t == w, t < l, t > l, t <= w, t != w, t.between?(w, l), t.eql?(w), t.clamp(Time.at(1), l)
p t <=> 3, t == 3, (t < 3 rescue [$!.class, $!.message]), t <=> nil
class R; def <=>(o) = o <=> self; end
p t <=> R.new, t == R.new
p [Time.at(3), Time.at(1)].sort == [Time.at(1), Time.at(3)]
class W2; attr_reader :t; def initialize(t) = @t = t; def <=>(o) = (o.is_a?(Time) ? t <=> o : nil); def ==(o) = o == t; end
t = Time.at(10); w = W2.new(Time.at(10))
p [t] == [w], [w] == [t], { a: t } == { a: w }, { a: w } == { a: t }, [[t]] == [[w]], [t].include?(w), [t].index(w), [t, 1] - [w], [t].eql?([w])
p [t] == [Time.at(10)], [t] == [3]
S = Struct.new(:a); p S.new(t) == S.new(w), [t].count(w)
class R; def <=>(o) = o <=> self; end
p [t] == [R.new], [Time.at(1)].include?(R.new), [t] == [Object.new]
class Time
  alias_method :orig_cmp, :<=>
  def <=>(o) = o.is_a?(Integer) ? orig_cmp(Time.at(o)) : orig_cmp(o)
end
t = Time.at(10)
p t <=> 10, t == 10, t < 11, t > 11, t <= 10, t >= 11, t != 10, t.between?(1, 20), t.clamp(11, 20), t === 10
p t == Time.at(10), t.eql?(10), (Time.at(1)..Time.at(20)).cover?(10)
p [Time.at(9), t].max == t, { t => 1 }[Time.at(10)]
p (t < "x" rescue $!.message)
