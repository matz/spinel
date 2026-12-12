# A program's own load, system, spawn or exec, called with no argument on
# a boxed receiver, runs the program's method; where the receiver is
# Kernel itself, the call is CRuby's ArgumentError.
require "json"

class Gadget
  def load = "gadget load"
  def system = "gadget system"
  def spawn = "gadget spawn"
  def exec = "gadget exec"
end

class Widget
  def initialize(x) = @x = x
  def run = [@x.load, @x.system, @x.spawn, @x.exec]
end

puts Widget.new(Gadget.new).run

def item_of(args) = args.fetch(:item, nil)
item = item_of({item: Gadget.new})
puts item.system

def go(i, m)
  r = [Gadget.new, Kernel][i]
  m == :load ? r.load : r.system
rescue ArgumentError => e
  "#{e.class}: #{e.message}"
end

puts go(0, :load), go(1, :load), go(1, :system)
p JSON.parse("[1]")
