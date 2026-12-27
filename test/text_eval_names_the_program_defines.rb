# A program's own class_eval or instance_eval answers for the receivers that
# have it, also with a String only the run knows.
def src = ["a", "b"].join

class Own
  def self.class_eval(text) = "own #{text}"
end

class Kid
  def class_eval(text) = "kid #{text}"
end

class String
  def instance_eval(text) = "re #{text}"
end

class Foo; end

def rc(value) = value

p rc(Own).class_eval(src)
p Own.class_eval(src)
p [Own, Foo][ARGV.size].class_eval(src)
p [Kid.new, 1][ARGV.size].class_eval(src)
p "x".instance_eval(src)
p Kid.new.class_eval(src)

# by a nested path and a path from the root
module Outer
  class Own
    def self.class_eval(text) = "nested #{text}"
    def self.module_eval(text) = "module #{text}"
  end
end

p Outer::Own.class_eval(src), Outer::Own.module_eval(src)
p ::Outer::Own.class_eval(src), ::Own.class_eval(src)
