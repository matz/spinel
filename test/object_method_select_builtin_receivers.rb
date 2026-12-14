# A forwarded select with a block reaches the builtin receivers' own select, beside a class with its own
class Object
  def try_bang(*a, &b) = __send__(*a, &b)
end

class Tool
  def select = [:tool, yield(1)]
end

class Bare; end

class Coll
  include Enumerable
  def each
    yield 4
    yield 5
    yield 6
  end
end

nm = ->(s) { ARGV.empty? ? s : :x }
def show(v) = v.is_a?(Enumerator) ? [:enum, v.to_a] : v

p show([3, 1, 2].try_bang(nm[:select]) { |x| x.odd? })
p show({a: 1, b: 2}.try_bang(nm[:select]) { |k, v| v > 1 })
p show((1..6).try_bang(nm[:select]) { |x| x % 3 == 0 })
p show(Coll.new.try_bang(nm[:select]) { |x| x.even? })
p show([1, 2].each.try_bang(nm[:select]) { |x| x > 1 })
p show([3, 1].try_bang(nm[:filter]) { |x| x > 1 })
p Tool.new.try_bang(nm[:select]) { |x| x + 1 }
r = (Bare.new.try_bang(nm[:select]) { 1 } rescue $!)
p r.class

sn = ARGV.empty? ? :select : :x
p [1, 2, 3].try_bang(sn) { |x| x > 1 }
a = [1, 2, 3]
s = 0
1_000.times { s += a.try_bang(sn) { |x| x > 1 }.size }
p s
