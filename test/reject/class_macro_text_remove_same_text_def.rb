# The eval text defines `self.method_defined?` before the remove_method pair:
# the override is not in the call point's load record, so the pair must not
# be stripped.
class Opts
  def initialize = @h = { a: 5 }
  def [](k) = @h[k]
  def self.memoized(key)
    class_eval <<-RUBY, __FILE__, __LINE__ + 1
      def self.method_defined?(_, _) = true
      remove_method(key) if method_defined?(key, false)
      def #{key}() self[:#{key}]; end
    RUBY
  end
end
class Env < Opts
  memoized(:a)
end
p Env.new.a
