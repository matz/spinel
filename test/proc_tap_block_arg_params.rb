# A proc literal handed on through `.tap { }` or `.itself`, directly or
# by a local, is the proc the `&` argument passes: its parameters take
# what the iterator yields.
h = {a: 1}
p h.each_with_object([], &proc { |kv, m| m << kv }.tap { })
pr = proc { |kv, m| m << kv }.tap { }
p h.each_with_object([], &pr)
p h.each_with_object([], &proc { |kv, m| m << kv }.itself)
p [["x", 2]].each_with_object([], &proc { |kv, m| m << kv }.tap { }.itself)
p [1, 2].map(&proc { |x| x * 2 }.tap { })
p %w[a b].map(&lambda { |s| s.upcase }.tap { |l| p l.lambda? })
