# inject with an Array or a Hash for the seed and a block that answers another kind: the accumulator holds either
p [1, 2].inject([5]) { |a, b| [a, b].size }
p [1, 2].inject({ k: 5 }) { |a, b| [a, b].size }
p [1, 2].inject(k: 5) { |a, b| [a, b].size }
p [1, "x"].inject(k: 5) { |a, b| [a, b].size }
p [1, 2].inject([5]) { |a, b| "#{a}#{b}" }
p [1, 2].inject([5]) { |a, b| { x: b } }
p [1, 2].inject({ a: 1 }) { |a, b| [b] }
p [1, 2].inject([5]) { |a, b| :sym }
p [1, 2].inject([5]) { |a, b| 1..b }
p [1, 2].inject([5]) { |a, b| b * 1.5 }
p [1, 2].inject([5]) { |a, b| nil }
p (1..3).reduce(k: 5) { |a, b| [a, b].size }
p({ a: 1 }.inject(k: 5) { |a, b| [a, b].size })
r = [3, 4].inject([1]) { |a, b| a.is_a?(Array) ? a.size + b : a + b }
p r, r + 1

def folded(x) = x.inject([5]) { |a, b| [a, b].size }
p folded([1, 2]), folded([1, "x"]), folded({ a: 1 }), folded(1..4)

class Walk
  include Enumerable
  def each
    yield({ k: 1 })
    yield 1
  end
end
p Walk.new.inject(k: 5) { |a, b| [a, b].size }

# the ones that stay the seed's kind
p [1, 2].inject([5]) { |a, b| a << b }
p [1, 2].inject([5]) { |a, b| a << b; a }
p [1, 2].inject({ 1 => 2 }) { |a, b| a[b] = 3; a }
p [1, "x"].inject(k: 5) { |a, b| a.merge(z: b) }
