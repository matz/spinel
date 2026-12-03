# A builtin module or class held in a value (an Array element, a
# parameter, an instance variable, a call's answer) answers its own module
# functions and class methods, as a call on its constant does
def id(v) = v

p [Math, 1][0].sqrt(4.0)
p [Math, 1][0].lgamma(1.0)
p id(Math).sqrt(9.0)
p [Integer, 1][0].sqrt(17)
p [File, 1][0].basename("/a/b.rb")
p [Dir, 1][0].glob("/nonexistent*")
p id(Dir).glob("/nonexistent*")
p [Process, 1][0].pid.is_a?(Integer)
p id(Process).pid.is_a?(Integer)
@m = Math
p @m.hypot(3.0, 4.0)
def math_module = Math
p math_module.cbrt(27.0)

# a builtin's constants by a name written out
p [IO, 1][0].const_get(:SEEK_SET)
p [File, 1][0].const_get(:RDONLY) == File::RDONLY
p id(IO).const_get(:SEEK_END)
p [Math, 1][0].const_get(:PI)
p [Process, 1][0].const_defined?(:WNOHANG)
p id(Process).const_defined?(:WNOHANG)
p [IO, 1][0].const_defined?(:NO_SUCH_CONSTANT)

# Module's reflection on a class or module held in a value
class Shape
  LIMIT = 5
  def self.unit = 1
end
module Marker; end
p [Shape, 1][0].class_eval { 42 }
p id(Shape).module_eval { self }
p [Shape, 1][0].class_exec(5) { |x| x + 1 }
p [Shape, 1][0].singleton_methods
p id(Shape).singleton_methods
p [Marker, 1][0].singleton_class?
p [Shape, IO][0].const_get(:LIMIT)

# any other value raises CRuby's NoMethodError
[[1, Math], [nil, Math], [String, Math]].each do |pair|
  begin
    pair[0].sqrt(4.0)
  rescue NoMethodError => e
    p e.message
  end
end
begin
  id(String).sqrt(4.0)
rescue NoMethodError => e
  p e.message
end
[1, nil].each do |v|
  begin
    [v, Shape][0].class_eval { 42 }
  rescue NoMethodError => e
    p e.message
  end
end
