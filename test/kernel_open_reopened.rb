# A Kernel#open of the program's own that calls the one it replaces
module Kernel
  alias plain_open open
  def open(name, *rest, &blk) = name == "x" ? :mine : plain_open(name, *rest, &blk)
end
p open("x"), open("/dev/null").class

# a bare open with a splat finds the class's, above or below the caller
def spread(*args) = open(*args)
p spread("x")
class Up
  def open(*args) = [:up, args]
end
class Down < Up
  def go(*args) = open(*args)
end
p Down.new.go(1, 2)

# a subclass's own open takes the call its parent's method makes
class Loader
  def load(name) = open(name).class
  def load_all(*names) = open(*names).class
end
class Fake < Loader
  def open(name) = "fake #{name}"
end
p Fake.new.load("x"), Fake.new.load_all("x"), Loader.new.load("/dev/null"), Loader.new.load_all("/dev/null")
