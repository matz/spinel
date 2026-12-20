# A mutable String local mutated by a residual before class_eval must not
# match `def a` from its pre-mutation snapshot bytes.
class Opts
  def self.memoized
    key = +"a"
    key.replace("other")
    class_eval <<-RUBY, __FILE__, __LINE__ + 1
      remove_method(key) if method_defined?(key, false)
      def a() 1; end
    RUBY
  end
end
class Env < Opts
  def other = 2
  memoized
end
p Env.new.respond_to?(:other)
