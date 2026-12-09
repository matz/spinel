# `super(*a)` in `self.new` dispatches through initialize version entries even
# when the definitions take optional parameters.
class K
  attr_reader :v
  def initialize(a = 1) = @v = a
  def self.new(*a) = super(*a)
end
f = -> { [K.new.v, K.new(5).v] }
p f.()
class K; def initialize(a = 2) = @v = a * 10; end
p f.()
