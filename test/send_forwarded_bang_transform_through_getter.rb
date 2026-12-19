# A method_missing that hands each call on to a memoized Hash by a
# run-time name, splatting its arguments and passing its block: the
# Hash's transform_values! and transform_keys! change the Hash the getter
# answers, keys of another kind included.
class Bag
  def method_missing(meth, *args, &block)
    store.send(meth, *args, &block)
  end

  private

  def store = (@store ||= {a: 1, b: 2})
end

class Widget
  def size = 0
end

o = [Bag.new, Widget.new][ARGV.size]
name = "si" + "ze"
p o.public_send(name)
p o.max { |x, y| x[1] <=> y[1] }
p o.transform_values! { |v| v * 10 }
p o.transform_keys! { |k| k.to_s }
p o.max_by { |k, v| v }
def run(h, m, *a, &b) = h.send(m, *a, &b)
h = {a: 1, b: 2}
p run(h, ARGV.empty? ? :transform_values! : :keys) { |v| v + 1 }
p h
