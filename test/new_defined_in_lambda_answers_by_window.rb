# A `def self.new` a lambda makes answers a `new` only once the lambda has run: before it, the builtin
# constructor runs.
class K; attr_reader :v; def initialize(x = 0) = @v = x; end
l = -> { class K; def self.new(x) = super(x * 3); end }
p K.new(1).v
p [K.new(2).v, K.new(3).v]
k = K
p k.new(4).v
l.call
p K.new(1).v
p k.new(4).v
