# to_h with a block on a local that may hold a Float: a Struct's, a Hash's or
# a Range's pair errors name no index, an Array's do.
class P
  def to_ary = [:p, 1]
end
def t2(r)
  r = -0.0 if ARGV.size > 99
  begin; p r.to_h { |k| k.is_a?(Array) ? 7 : [k, 1] }; rescue TypeError => e; p [r.class, e.message]; end
  begin; p r.to_h { |k, v| P.new }; rescue => e; p [r.class, e.class, e.message]; end
  begin; p r.to_h { |k, v| "s" }; rescue => e; p [r.class, e.class, e.message]; end
  begin; p r.to_h { |k, v| [1, 2, 3] }; rescue => e; p [r.class, e.class, e.message]; end
end
t2(1..3)
t2({a: 1, b: 2})
t2([[1, 2], 3])
S = Struct.new(:x, :y)
def t(r)
  r = -0.0 if ARGV.size > 99
  begin; r.to_h { 5 }; rescue TypeError => e; p [r.class, e.message]; end
  begin; r.to_h { [5] }; rescue ArgumentError => e; p [r.class, e.message]; end
  p r.to_h { |a, b| [b, a] }
end
t(S.new(1, 2))
t({a: 1})
t([[1, 2]])

# nil and the booleans are named as values; a Hash's or a Struct's keys
# that a block of one parameter maps over are no Array receiver.
[(1..2), {a: 1}, Struct.new(:a).new(1)].each do |r|
  [nil, true, false, 5].each do |v|
    begin
      p r.to_h { |k| v }
    rescue => e
      p [e.class, e.message]
    end
  end
end
