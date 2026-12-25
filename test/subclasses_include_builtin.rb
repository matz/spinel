# Whether a class of the program is a direct subclass of a builtin.
class Plain; end
class Under < Plain; end
class Obj < Object; end
class MyErr < StandardError; end
class Deep < MyErr; end
class Arg < ArgumentError; end
p Object.subclasses.include?(Plain)
p Object.subclasses.include?(Under), Object.subclasses.include?(Obj)
p StandardError.subclasses.include?(MyErr)
p StandardError.subclasses.include?(Deep), StandardError.subclasses.include?(Arg)
p StandardError.subclasses.include?(Plain), Object.subclasses.include?(MyErr)
p ArgumentError.subclasses.include?(Arg)
class Plain; def x = 1; end
p Object.subclasses.include?(Plain)
begin
  p Object.subclasses.include?(Later)
rescue NameError => e
  puts e.message
end
class Later; end

# a class opened twice at the top level, and one declared once inside a module
class Twice < StandardError; end
class Twice; end
p StandardError.subclasses.include?(Twice), Object.subclasses.include?(Twice)
module Nest
  class Only < StandardError; end
  p StandardError.subclasses.include?(Only)
end
