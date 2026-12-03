# A `&b` argument whose local is nil at first and gets its Proc inside a
# block: sort, sort!, max, min and minmax call the Proc as their comparator.
b = nil
[1].each { b = proc { |x, y| y <=> x } }

# an Integer Array
p [3, 1, 2].sort(&b)
p [3, 1, 2].sort(&b).first
p [3, 1, 2].max(&b)
p [3, 1, 2].min(&b)
p [3, 1, 2].max(2, &b)
p [3, 1, 2].min(2, &b)
p [3, 1, 2].minmax(&b)
a = [3, 1, 2]
a.sort!(&b)
p a

# a String Array
p %w[b a c].sort(&b)
p %w[b a c].max(&b)
p %w[b a c].min(&b)
p %w[b a c].minmax(&b)
w = %w[b a c]
p w.sort!(&b)

# a Float Array
p [1.5, 0.5, 2.5].sort(&b)
p [1.5, 0.5, 2.5].max(&b)
p [1.5, 0.5, 2.5].min(&b)

# an Array of Arrays, a Range, and Arrays other calls return
p [[2, "b"], [1, "a"]].sort(&b)
p (1..3).sort(&b)
p [3, 1, 2, nil].compact.sort(&b)
p [1, 2].each_slice(1).sort(&b)
p [3, 1, 2].each_with_index.sort(&b).first

# the Proc called by name in a literal block, with String elements
p %w[b a c].max { |x, y| b.call(x, y) }
p %w[b a c].min { |x, y| b.call(x, y) }

# a local that stays nil passes no block
n = nil
[1].each { n = nil }
p [3, 1, 2].sort(&n)
p [3, 1, 2].max(&n)
p [3, 1, 2].min(&n)

# a Proc of one parameter beside them
k = nil
[1].each { k = proc { |x| -x } }
p [3, 1, 2].sort_by(&k)
p [3, 1, 2].min_by(&k)
p [3, 1, 2].max_by(&k)

# a comparator chosen by an option: nil or a Proc
def order(xs, desc)
  cmp = nil
  cmp = proc { |a, b| b <=> a } if desc
  [xs.sort(&cmp), xs.max(&cmp), xs.min(&cmp), xs.minmax(&cmp), xs.max(2, &cmp)]
end
p order([3, 1, 2], true)
p order([3, 1, 2], false)
def order_s(xs, desc)
  cmp = nil
  cmp = proc { |a, b| b <=> a } if desc
  [xs.sort(&cmp), xs.max(&cmp), xs.min(&cmp), xs.minmax(&cmp), xs.max(2, &cmp)]
end
p order_s(%w[b a c], true)
p order_s(%w[b a c], false)
cmp2 = ARGV.empty? ? nil : proc { |a, b| b <=> a }
p [3, 1, 2].sort(&cmp2), %w[b a c].min(&cmp2)

# the block that sets the local does not run
m = nil
[1].each { m = proc { |x, y| y <=> x } } if ARGV.size > 3
p [3, 1, 2].sort(&m)
p [3, 1, 2].max(&m)
p [3, 1, 2].min(&m)
p [3, 1, 2].minmax(&m)
p [3, 1, 2].max(2, &m)
x = [3, 1, 2]
p x.sort!(&m)
p %w[b a].sort(&m)

# a comparator that is a computed expression: read once, after the receiver
def recv3 = (puts "recv"; [3, 1, 2])
def blk_of(c) = (puts "blk"; c)
cbs = [proc { |a, b| b <=> a }, nil]
xs = [3, 1, 2]
p xs.sort(&cbs[0]), xs.max(&cbs[0]), xs.min(&cbs[0]), xs.minmax(&cbs[0])
p xs.sort(&cbs[1]), xs.max(&cbs[1]), xs.minmax(&cbs[1])
p %w[b a c].sort(&cbs[0]), %w[b a c].max(&cbs[0])
p recv3.sort(&blk_of(cbs[0]))
p recv3.max(&blk_of(cbs[1]))
i = 0
p [3, 1, 2].minmax(&cbs[(i += 1) - 1]), i
tbl = { c: cbs[0] }
p xs.sort(&tbl[:c]), xs.sort(&tbl[:none])
@cmp = cbs[0]
p [3, 1, 2].sort(&@cmp), [3, 1, 2].min(&@cmp)

# the receiver's call assigns the comparator's instance variable
def set_cmp = (@cmp = proc { |a, b| b <=> a }; [3, 1, 2])
def clear_cmp = (@cmp = nil; [3, 1, 2])
@cmp = nil
p set_cmp.sort(&@cmp), clear_cmp.sort(&@cmp), set_cmp.max(&@cmp), clear_cmp.minmax(&@cmp)

# a comparator that is neither nil nor a Proc: the call's own TypeError;
# a Method object is called as a Proc is
no = [false, 1][0]
begin
  p [3, 1].sort(&no)
rescue TypeError => e
  p e.class
end
def desc(a, b) = b <=> a
mo = [method(:desc), nil][0]
p [3, 1, 2].sort(&mo), [3, 1, 2].max(&mo)

# a Symbol and an object with a to_proc convert as `&` converts them, and
# the comparator is read once, whatever it is
class Rev
  def to_proc = proc { |a, b| b <=> a }
end
class BadTP
  def to_proc = 5
end
$reads = 0
def once(v) = ($reads += 1; v)
[false, nil, proc { |a, b| b <=> a }, method(:desc), :<=>, Rev.new, BadTP.new, 5].each do |c0|
  $reads = 0
  r = [:sort, :max, :min, :minmax].map do |m|
    xs = [3, 1, 2]
    case m
    when :sort then xs.sort(&once(c0))
    when :max then xs.max(&once(c0))
    when :min then xs.min(&once(c0))
    else xs.minmax(&once(c0))
    end
  rescue TypeError => e
    e.message
  end
  p r, $reads
end

# a comparator read from an Array at one call, beside a method whose Array
# parameter is sorted with an instance variable that is nil
class Sorter
  def initialize(c) = @c = c
  def top(xs) = xs.sort(&@c).last(2).reverse
end
tbl2 = [proc { |a, b| b <=> a }, nil]
p [3, 1, 2].sort(&tbl2[0]).last(2).reverse
p Sorter.new(nil).top([3, 1, 2])

# a receiver that assigns the comparator's local runs ahead of its read
rc = [nil, 1][0]
mk = -> { rc = proc { |a, b| b <=> a }; [1, 3, 2] }
p mk.call.sort(&rc)
rc = [nil, 1][0]
p mk.call.max(&rc)
rc = [nil, 1][0]
p mk.call.min(&rc)
rc = [nil, 1][0]
p mk.call.minmax(&rc)
rc = [nil, 1][0]
p (rc = proc { |a, b| b <=> a }; [5, 6]).sort(&rc)
clr = -> { rc = nil; [4, 9, 7] }
p clr.call.sort(&rc)

# a `&.` call on nil is nil, and its comparator is not converted
def safe_sort(xs, cmp) = xs&.sort(&cmp)
def safe_max(xs, cmp) = xs&.max(&cmp)
p safe_sort(nil, [false, 1][0]), safe_sort([2, 1], [nil, 1][0])
p safe_max(nil, [5, nil][0]), safe_max([1, 2], ->(a, b) { b <=> a })
begin
  safe_sort([2, 1], [false, 1][0])
rescue TypeError => e
  p e.message
end
