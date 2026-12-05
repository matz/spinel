# A class-body macro's def stands in module Math::Macros, inside a
# reopened builtin module, and reads PI in a statement it leaves as
# written. Ruby finds Math::PI, a builtin's own constant (CRuby:
# [3.141592653589793] "a"), which no write of the program's makes; the
# top-level PI = 3 is not the one read. A scope that may hold a builtin's
# constants is not taken; refused.
PI = 3
module Math
  module Macros
    def log = (@log ||= [])
    def mac(name)
      log << PI
      define_method(name) { name.to_s }
    end
  end
end
class Todo
  extend Math::Macros
  mac :a
end
p Todo.log
p Todo.new.a
