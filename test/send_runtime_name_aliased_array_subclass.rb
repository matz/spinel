# A send by a run-time name on an instance of a class below a builtin named by a
# constant that holds it (Kept = Array) reaches the builtin's methods.
module Holder
  ::Kept = Array
end
class List < Kept; end
list = List.new
p list.send([:size, :itself][ARGV.size]), list, List.superclass
Store = Hash
class Bag < Store; end
b = Bag.new
b[:a] = 1
p b.public_send([:keys, :itself][ARGV.size]), b.send([:size, :itself][ARGV.size])
