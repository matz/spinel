# The text removes the method ahead of its def, and the class has a
# method_removed hook that the removal runs. Not expanded.
class Opts
  def initialize = @h = { a: 5 }
  def [](k) = @h[k]
  def self.method_removed(n) = puts("removed #{n}")
  def self.memoized(key, &block)
    class_eval <<-RUBY, __FILE__, __LINE__ + 1
      remove_method(key) if method_defined?(key, false)
      def #{key}() self[:#{key}]; end
    RUBY
  end
end
class Env < Opts
  def a = :old
  memoized(:a) { 1 }
end
p Env.new.a
