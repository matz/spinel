# Object, or Object and a builtin, define a method that another builtin has:
# that builtin keeps its own beside a BasicObject subclass too, whose
# instances raise NoMethodError.
class Object
  def upcase = 4
  def round(n = 0) = 40 + n
  def name = :object
end
class String; def upcase = 6; end
class Blank < BasicObject; end
class Below < Blank; end
class Own < BasicObject; def upcase = 9; end
class Ghost < BasicObject
  def method_missing(name, *args) = name
end
class K; end

def try
  p yield
rescue NoMethodError => e
  puts e.message
end
[:a, 1, "s", nil, K.new, Own.new, Ghost.new, Blank.new, Below.new].each { |v| try { v.upcase } }
[1.26, 3, "x", Blank.new].each { |v| try { v.round } }
[1.26, 3, "x", Blank.new].each { |v| try { v.round(1) } }
[K, 1, Blank.new].each { |v| try { v.name } }
x = [:a, 1]
p x[0]&.upcase, x[1]&.upcase
