# a program with an each and a + of its own classes still has a list of modules read
class Coll
  include Enumerable
  def each
    yield 1
  end
  def +(o) = self
end
module Walk
  def each
    yield 2
  end
end
class Other
  include Walk
  include Enumerable
end
module A; def a = 1; end
module B; def b = 2; end
class K
  M = [A].freeze
  (M + [B]).each { |m| include m }
end
p K.new.a, K.new.b, Coll.new.to_a, Other.new.to_a
