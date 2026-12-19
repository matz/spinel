# Explicit `key()` is a method call, not a read of the macro's local `key`:
# the remove_method pair targets `self.key` and must not be stripped.
class Opts
  def initialize = @h = { a: 5, other: 6 }
  def [](k) = @h[k]
  def self.key = :other
  def self.memoized(key)
    class_eval <<-RUBY, __FILE__, __LINE__ + 1
      remove_method(key()) if method_defined?(key(), false)
      def #{key}() self[:#{key}]; end
    RUBY
  end
end
class Env < Opts
  def other = :mine
  memoized(:a)
end
p Env.instance_methods(false).sort
