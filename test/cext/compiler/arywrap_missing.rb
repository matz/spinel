require_relative "arywrap"
# no conversion to an Array is written here but the one method_missing answers
class Lazy
  def method_missing(name, *args) = name == :to_a ? [1, 2] : super
  def respond_to_missing?(name, all) = name == :to_a || super
end
p AryWrap.as_array(Lazy.new), AryWrap.as_array(3)
