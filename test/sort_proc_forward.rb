# A comparator handed as a Proc value (`sort(&pr)`, a method's own `&b`
# where the method is not inlined) orders the elements; it was dropped.
desc = ARGV.empty? ? proc { |x, y| y <=> x } : nil

p [3, 1, 2].sort(&desc)
p %w[b c a].sort(&desc)
p [1.5, 3.5, 2.5].sort(&desc)
p [3, 1, 2].max(&desc)
p [3, 1, 2].min(&desc)
p [3, 1, 2].max(2, &desc)
p [3, 1, 2].min(2, &desc)
p [3, 1, 2].minmax(&desc)
a = [3, 1, 2]
a.sort!(&desc)
p a

def ordered(t, &b) = (b ? t.sort(&b) : t)
p ordered([3, 1, 2]) { |x, y| y <=> x }
p ordered([1, 2])

def top(t, n, &b) = (b ? t.max(n, &b) : t.max(n))
p top([3, 1, 4, 2], 2) { |x, y| y <=> x }
p top([3, 1, 4, 2], 2)

none = ARGV.empty? ? nil : proc { |x, y| y <=> x }
p [3, 1, 2].sort(&none)
p [3, 1, 2].max(&none)
p [3, 1, 2].minmax(&none)

# the forward's own block, through a send the method is inlined into
def fwd(t, m, *a, &b) = t.__send__(m, *a, &b)
p fwd([3, 1, 2], :max) { |x, y| y <=> x }
p fwd([3, 1, 2], :min) { |x, y| y <=> x }
p fwd([3, 1, 2], :sort) { |x, y| y <=> x }
