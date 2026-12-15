# A method added to Object that sends a name Kernel has privately reaches a class's own method of that name
require "delegate"

module Tryable
  def try(*args, &b) = public_send(*args, &b)
  def try_bang(*args, &b) = __send__(*args, &b)
end
class Object; include Tryable; end

class Tool
  def select = yield(5)
  def format(x) = "tool #{x}"
end

class Plain
end

t = Tool.new
p t.try_bang(:select) { |a| a + 2 }
p t.try(:select) { |a| a + 3 }
p t.try(:format, 2)
p t.try_bang(:format, 1)
p SimpleDelegator.new(Tool.new).try_bang(:select) { |a| a + 4 }
p SimpleDelegator.new(Tool.new).try(:format, 5)

begin
  Plain.new.try(:select)
rescue NoMethodError => e
  p e.class
end
p Plain.new.try_bang(:format, "%d", 3)

class Dice
  def rand = 4
end

class Loaded
  def rand(n = 0) = n + 6
end

Wild = Class.new do
  def rand(*) = 8
end

name = ->(s) { ARGV.empty? ? s : :x }
p Dice.new.try_bang(name[:rand])
p Dice.new.try(name[:rand])
p Loaded.new.try_bang(name[:rand])
p Loaded.new.try_bang(name[:rand], 3)
p Wild.new.try_bang(name[:rand])
p Wild.new.try(name[:rand], 1)
p Tool.new.try_bang(name[:format], 4)
