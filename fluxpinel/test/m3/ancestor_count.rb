# The count of the ancestors of a class has no limit: a class with 200
# modules answers each question about its ancestors as a small class does.

def show
  p yield
rescue => e
  p [e.class, e.message]
end

MODS = (0...200).map do |i|
  m = Module.new
  m.const_set(:"C#{i}", i)
  m.class_variable_set(:"@@v#{i}", i)
  m.define_method(:"m#{i}") { i }
  m.define_method(:which) { i }
  Object.const_set(:"Many#{i}", m)
  m
end

class Wide
  MODS.each { |m| include m }
  def own = :own
end

class Narrow < Wide
end

# the modules are in the list, the last one first
anc = Wide.ancestors
p anc.size - Object.ancestors.size
p anc[1], anc[200], anc[201]
p Narrow.ancestors.size - anc.size

# include? and the comparison of classes see the far end of the list
p Wide.include?(Many0), Wide.include?(Many199), Narrow.include?(Many0)
p Wide < Many0, Wide <= Many0, Many0 > Wide, Many0 >= Narrow
p Wide <=> Many0, Many0 <=> Wide, Many0 <=> Many1
p Wide.new.is_a?(Many0), Many0 === Narrow.new

# method lookup and the lists of the methods
w = Narrow.new
p w.m0, w.m199, w.which
p Wide.instance_methods.include?(:m0), Wide.instance_methods.include?(:m199)
p Wide.instance_methods(false)
p w.methods.include?(:m0), w.public_methods.include?(:m0)
p Wide.method_defined?(:m0), w.respond_to?(:m0)
p Wide.instance_method(:m0).owner

# undef in the class hides a method of a far module
class Narrow
  undef m0
end
show { w.m0 }
p Narrow.instance_methods.include?(:m1), Wide.new.m0

# the constants of a far module
p Wide::C0, Wide::C199, Narrow::C0
p Wide.const_get(:C0), Wide.const_defined?(:C0)
p defined?(Wide::C0), defined?(Wide::Absent)
p Wide.constants.include?(:C0), Wide.constants.size
p Wide.constants(false)
p Wide.const_source_location(:C0).class
class Wide
  def far = C0 + C199
end
p w.far

# the class variables of a far module
p Wide.class_variable_get(:@@v0), Wide.class_variable_defined?(:@@v0)
p Wide.class_variables.include?(:@@v0), Wide.class_variables.size
p Wide.class_variables(false)

# an extend of many modules: the class method side
class Wide
  MODS.each { |m| extend m }
end
p Wide.m0, Wide.which, Wide.singleton_class.include?(Many0)
p Wide.singleton_class.ancestors.index(Many0) - Wide.singleton_class.ancestors.index(Many199)
p Wide.methods.include?(:m0), Wide.singleton_methods.include?(:m0), Narrow.m1

# prepend of many modules
class Front
  def which = [:front]
  MODS.each { |m| prepend m }
end
p Front.ancestors.index(Front), Front.new.which, Front < Many0
