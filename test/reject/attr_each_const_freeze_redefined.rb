class Array
  def freeze; clear; self; end
end
class A
  NAMES = [:a, :b].freeze
  NAMES.each { |n| attr_reader n }
end
p A.instance_methods(false).sort
