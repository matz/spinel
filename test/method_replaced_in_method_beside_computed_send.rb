# A method whose class_eval replaces methods of another class, in a program
# whose computed sends the compiler cannot follow: a call ahead of it takes
# the class's own method still, a call after it the new one.

# reads a method its module gives itself further down
module Conf
  class Reader
    def read(h) = h[Conf.key]
  end
  def self.key = "k"
end

class Box
  def initialize(v) = @v = v
  def show(style = nil) = "box #{@v}"
  def self.make(v, o = nil) = new(v)
end

def patch
  Conf.module_eval do
    def self.key = "late"
  end
  Box.class_eval do
    def show(style = nil) = "BOX #{@v}"
    def self.make(v, o = nil) = new(v * 2)
  end
end

class Caller
  def add(a, b) = a + b
  def any(name, *args) = __send__(name, *args)
end

def report
  p Box.make(3).show, Box.make(4, 1).show(:wide)
  p [Box.new(5)].map(&:show)
  p Conf::Reader.new.read({"k" => 1, "late" => 2})
end

p Caller.new.any(ARGV[0] || :add, 1, 2)
report
patch
report
