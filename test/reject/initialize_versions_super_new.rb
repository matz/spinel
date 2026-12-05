# `super` in a `self.new` builds the class as Class#new does, but no entry
# over the initialize versions is made for it: with optional parameters
# the constructor would run the last definition whatever has run, so the
# construction is refused at its line (docs/limitations.md).
# spinel: reject-unsupported: a construction of a class whose initialize takes optional parameters
class K
  attr_reader :v
  def initialize(a = 1) = @v = a
  def self.new(*a) = super(*a)
end
f = -> { [K.new.v, K.new(5).v] }
p f.()
class K; def initialize(a = 2) = @v = a * 10; end
p f.()
