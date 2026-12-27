# include Enumerable in a class method that the class body runs: refused.
class J
  def self.setup = include(Enumerable)
  setup
  def each = yield(1)
end
p J.new.map { |x| x + 1 }
