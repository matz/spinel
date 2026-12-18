# A program with a class whose superclass is a class of an autoload of a
# path of the run (chaingem).
require "chaingem"

class Kid < Chaingem::Base
  def low = "low"
end

p Kid.new.hi, Kid.new.low
