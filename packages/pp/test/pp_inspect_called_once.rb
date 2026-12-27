# pp calls a value's own inspect once, as CRuby's does: with instance
# variables or without, alone or inside an Array
require "pp"

$calls = 0
class Bare
  def inspect
    $calls += 1
    "bare"
  end
end
class Held
  def initialize = @a = [1]
  def inspect
    $calls += 1
    "held"
  end
end

pp Bare.new
p $calls
pp Held.new
p $calls
pp [Bare.new, Held.new]
p $calls
x = Bare.new.pretty_inspect
p x, $calls
