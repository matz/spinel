# A program with a class whose superclass is a class of an autoload of a
# path of the run (classgem).
require "classgem"

class Kid < Classgem::Base
  def low = "low"
end

p Kid.new.hi, Kid.new.low
