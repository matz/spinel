# spinel: not-cruby -- CRuby runs Enumerable's map in the last call ([2, 4]) and in Sub's first ([12]); Spinel raises NotImplementedError and prints [:base]
# A call of dbl ahead of the later `map`, which it would run, raises in the one plain shape; the others run as before.
at_exit { puts $!.class if $! }
module Enumerable
  def dbl(*a) = map { |x| x * 2 }
  def again = map { |x| x }
  def again = :again
end

# a call in the class body, after the later def
class Crate
  extend Enumerable
  def self.each = yield(1)
end
$crate = -> { Crate.dbl }
class Crate
  def self.map = [:crate]
  p $crate.call
end
class Deck
  extend Enumerable
  def self.each = yield(2)
end
$deck = -> { Deck.dbl }
class Deck
  class << self
    def map = [:deck]
  end
  p $deck.call
end
class Tray
  extend Enumerable
  def self.each = yield(3)
end
$tray = -> { Tray.dbl }
class << Tray
  def map = [:tray]
  p $tray.call
end

# an argument that raises runs ahead of the call
class Pile
  extend Enumerable
  def self.each = yield(4)
end
begin
  p Pile.dbl(raise("argument failed"))
rescue RuntimeError => e
  puts e.message
end
def Pile.map = [:pile]

# a method with a second def, and a statement ahead of the later def
p Pile.again
class Stack
  extend Enumerable
  def self.each = yield(5)
end
stacked = -> { p Stack.dbl }
class Stack
  puts :opening
  def self.map = [:stack]
end
stacked.call

# the class's own dbl, and a superclass's map
class Own
  extend Enumerable
  def self.dbl = :own
end
p Own.dbl
def Own.map = [9]
class Base
  def self.map = [:base]
end
class Sub < Base
  extend Enumerable
  def self.each = yield(6)
end
p Sub.dbl
def Sub.map = [:sub]
p Sub.dbl

# the plain shape
class Bag
  extend Enumerable
  def self.each
    yield 1
    yield 2
  end
end
p Bag.first
p :on
p Bag.dbl
def Bag.map = [:late_map]
