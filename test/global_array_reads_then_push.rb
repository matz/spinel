# Calls that read a global's Array, then a push, a class-method call and a
# method list.

class A
  def self.tag = :a
  def self.rank = 1
  def test_a = :a
end

class B
  def self.tag = :b
  def self.rank = 2
  def test_b = :b
end

$classes = [A]
p $classes.nil?
p $classes.is_a?(Array)
p $classes.class
p $classes.respond_to?(:push)
p $classes.eql?([A])
p $classes.instance_of?(Array)
p $classes.kind_of?(Enumerable)
p $classes.values_at(0).size
p $classes.slice(0, 1).size
p $classes.zip([1]).size
p $classes.flatten.size
p ($classes & [A]).size
p ($classes | [A]).size
p ($classes * 2).size
p $classes.sort { |x, y| x.rank <=> y.rank }.size
p $classes.max { |x, y| x.rank <=> y.rank }.tag
p $classes.min { |x, y| x.rank <=> y.rank }.tag
p $classes.uniq { |k| k.rank }.size
p $classes.inject(0) { |s, k| s + k.rank }
p $classes.reduce(0) { |s, k| s + k.rank }
$classes.each_slice(1) { |s| p s.size }
$classes.each_cons(1) { |s| p s.size }
$classes.each_index { |i| p i }
$classes << B
p $classes.last.tag
$classes.each { |k| p k.tag }
$classes.each { |k| p k.public_instance_methods(false).sort }

$mixed = [A]
$mixed << "text"
p $mixed.first.public_instance_methods(false)
