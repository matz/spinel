# A program class's own method_defined?, public_method_defined? and
# const_get answer on its instance held in a boxed slot.
class Options
  def method_defined?(name) = true
  def public_method_defined?(name) = true
  def const_get(name) = :mine
end
o = Options.new
o = Comparable if ARGV.size > 99
p o.method_defined?(:x)
p o.public_method_defined?(:x)
p o.const_get(:X)
