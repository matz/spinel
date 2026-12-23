# The text writes a local of the parameter's name before the
# remove_method line reads it: the line removes another method. Not expanded.
class Opts
  def initialize = @h = { a: 5, other: 6 }
  def [](k) = @h[k]
  def self.memoized(key)
    class_eval <<-RUBY, __FILE__, __LINE__ + 1
      key = :other
      remove_method(key) if method_defined?(key, false)
      def #{key}() self[:#{key}]; end
    RUBY
  end
end
class Env < Opts
  def other = :mine
  memoized(:a)
end
p Env.new.a, (Env.new.other rescue :gone)
