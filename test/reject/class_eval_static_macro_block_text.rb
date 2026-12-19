# A class method that keeps its block and evals a text with a statement
# beside the def, which reads the method's parameter. Not grafted.
class Opts
  def initialize = @h = { user: "u", ssl: "s" }
  def [](k) = @h[k]
  def self.memoized_attributes = (@memoized_attributes ||= {})
  def self.memoized(key, &block)
    raise ArgumentError, "#memoized must be called with a block" unless block
    memoized_attributes[key.to_sym] = block
    class_eval <<-RUBY, __FILE__, __LINE__ + 1
      remove_method(key) if method_defined?(key, false)
      def #{key}() self[:#{key}]; end
    RUBY
  end
end
class POpts < Opts
  memoized(:user) { 1 }
  memoized(:ssl) { 2 }
end
p POpts.new.user, POpts.new.ssl, POpts.memoized_attributes.keys
