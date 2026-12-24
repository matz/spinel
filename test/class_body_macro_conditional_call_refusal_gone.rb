module Macros
  def attribute(name)
    declare_attribute(name)
    define_method(name) { name.to_s }
  end
end
class Model
  extend Macros
  def self.names = (@names ||= [])
  def self.declare_attribute(n) = names << n
end
class A < Model
  attribute :a if ARGV.any?
  attribute :b
end
class B < Model
  attribute :c unless ARGV.empty?
end
p A.names, B.names
p A.new.respond_to?(:a), A.new.respond_to?(:b), B.new.respond_to?(:c)
