# A `def initialize` in a lambda's class body makes no version of the
# method, so a construction that meets no placed def does not take
# BasicObject's initialize as proved: it passes keywords the lambda's def
# takes. The defs the program places run as written.

class K
  attr_reader :v
end
l = lambda { class K; def initialize(x, k: 1) = @v = x * k; end }
p((K.new(1).v rescue $!.class))
class K; def initialize(x) = @v = -x; end
p((K.new(3).v rescue $!.class))
p((K.new(2, k: 5).v rescue $!.class))

class L
  attr_reader :v
end
m = -> { class L; def initialize(x) = @v = x * 3; end }
p((L.new(1).v rescue $!.class))
m.call
class L; def initialize(x) = @v = x * 7; end
p((L.new(1).v rescue $!.class))

class M
  attr_reader :v
end
n = -> { class M; def initialize(x, k: 1) = @v = x * k; end }
n.call
p((M.new(2).v rescue $!.class))
p((M.new(2, k: 5).v rescue $!.class))
p((M.new(2, j: 5).v rescue $!.class))

class N
  attr_reader :v
end
q = lambda { class N; def initialize(x, k: 1) = nil; end }
q.call
p((N.new(2, k: 5).v rescue $!.class))
p((N.new(2, k: 5).class rescue $!.class))
class N; def initialize(x) = @v = -x; end
p((N.new(3).v rescue $!.class))
