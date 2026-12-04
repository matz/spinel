# merge! and update with a block on a Hash self: in a module included into
# Hash and in a reopened Hash, a block that reads the method's &block or a
# local, and merge!/update with a block on a boxed Hash value
module DeepMergeable
  def deep_merge!(other, &block)
    merge!(other) do |key, this_val, other_val|
      block ? block.call(key, this_val, other_val) : other_val
    end
  end

  def add_merge!(other)
    z = 10
    merge!(other) { |k, x, y| x + y + z }
  end
end

class Hash
  include DeepMergeable

  def sum_merge!(other) = merge!(other) { |k, x, y| x + y }
  def sum_update(h1, h2) = self.update(h1, h2) { |k, x, y| x * 10 + y }
end

p({ a: 1 }.deep_merge!({ a: 2 }) { |k, x, y| x + y })
p({ a: 1 }.deep_merge!({ a: 2, b: 3 }))
p({ a: 1 }.add_merge!({ a: 2 }))
p({ "a" => 1 }.sum_merge!({ "a" => 2, "b" => 4 }))
h = { b: 1 }
h.sum_merge!({ b: 5, c: 1 })
p h
p({ a: 1 }.sum_update({ a: 2 }, { a: 3 }))
p(({ a: 1 }.freeze.sum_merge!({ a: 2 }) rescue $!.class))
w = 7
x = [1].sum > 0 ? { a: 1 } : { "b" => 1 }
p x.merge!({ a: 2 }) { |k, a, b| a + b + w }
p x.update({ a: 1 }) { |k, a, b| a - b - w }
