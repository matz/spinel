# pr[*args] where pr is a lambda and args a local whose length only the
# run time knows (a reassignment the run skips): the Proc's call with
# every element, not an Array index's one or two.
pr = ->(a, b, c) { a + b + c }
args = [1, 2, 3]
args = args * 1.0 if args.is_a?(Float)
p pr[*args]
q = proc { |*xs| xs.sum }
more = [1, 2, 3, 4]
more = more.reverse if more.empty?
p q[*more]
idx = [1]
idx = idx + [2] if idx.empty?
p [10, 20, 30][*idx]
