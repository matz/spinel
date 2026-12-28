# A push of another kind into an Array a Proc's parameter takes, where the
# calls that run the Proc are out of the binders' sight (the Proc read
# into another local, chosen out of an Array, or taken by a method as its
# &block and run elsewhere): the Array is built as the general Array, as an
# Array on a path inference does not follow is, and the push is seen by
# the caller that holds it
b = proc { |v| v << :s; v }
x = b
p x[%w[t]]

c = proc { |v| v }
p [b, c][ARGV.size].call(%w[u])

m = proc { |v| v.map! { |i| i.to_sym }; v }
q = ARGV.empty? ? m : c
a = %w[a b]
q[a]
p a

def run(f, a) = f[a]
p run([m, 1][0], %w[w])

def keep(&blk) = blk
k = keep { |v| v << 1; v }
p k.call(%w[k])
p k.call([2.5])
