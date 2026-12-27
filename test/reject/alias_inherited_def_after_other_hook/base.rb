class Other
  def self.singleton_method_added(n)
    require_relative "sub" if n == :bar
  end
end
class Base
  def Other.bar = 1
  def foo = 42
end
