# A program that makes an object of a class of an autoload of a path of
# the run (classgem), by a bare name in a body of the module. spinel
# warns of no such read. The program has a class Base of its own at the
# top level, which is another class.
require "classgem"

class Base
  def own = "own"
end

module Classgem
  def self.make = Base.new
end

p Base.new.own, Classgem.make.hi
