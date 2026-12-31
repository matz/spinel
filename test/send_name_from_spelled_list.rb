# A block parameter over a list whose names the program spells is one of
# them, however the list is made: the call that makes it, and the other side
# of a Hash that holds built strings, make no name computed. A Proc takes no
# send of a computed name, so each of these was refused.
def over(o, names) = names.each { |n| p o.send(n) }
def pairs(o, h) = h.each { |n, label| puts label; p o.send(n) }

module Hooks
  def self.names = [:call, :arity]
end

def hooked(o)
  names = Hooks.names
  names.each { |n| p o.send(n) }
end

x = "one".size
three = proc { 3 }
over(three, [:call, :arity].freeze)
over(three, %i[call arity].select { |n| n })
hooked(three)
%w[call arity].map { |s| s.to_sym }.each { |n| p three.send(n) }
pairs(three, { call: "c#{x}", arity: "r" })
{ call: "k#{x}" }.each_key { |n| p three.send(n) }
{ "v#{x}" => :call }.values.each { |n| p three.send(n) }
h = {}
h[:call] = "s#{x}"
h.each_pair { |n, label| puts label; p three.send(n) }
