module Macros
  def attribute(name)
    define_method(name) { name.to_s }
  end
end
class Model
  extend Macros
end
class A < Model
  attribute :a if ARGV.any?
  attribute :b
end
p A.new.respond_to?(:a), A.new.respond_to?(:b)
