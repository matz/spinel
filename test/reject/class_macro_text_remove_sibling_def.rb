# An earlier text effect of the same macro call defines `self.method_defined?`:
# it is not in the call point's load record, so the later text's remove_method
# pair must not be stripped.
class Opts
  def self.memoized(key)
    class_eval "def self.method_defined?(_, _) = true"
    class_eval <<-RUBY, __FILE__, __LINE__ + 1
      remove_method(key) if method_defined?(key, false)
      def #{key}() 1; end
    RUBY
  end
end
class Env < Opts
  memoized(:a)
end
p Env.new.a
