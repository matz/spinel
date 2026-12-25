# A Method of a class method captured on a Class value whose class is known
# only at run time: a value a block yields, or one an Array holds. The
# Method renders, counts and lists as the class method does, and its
# super_method is the superclass's class method.
class Root
  def self.read(a, b = 1) = "Root #{a}"
end

class Parent < Root
  def self.read(x) = "Parent #{x}"
end

class Kid < Parent
end

def pass(k) = yield(k)

[Parent, Kid, Root].each do |k|
  m = [pass(k) { |v| v }.method(:read)].first
  p m
  p m.arity
  p m.parameters
  p m.name
  p m.receiver
  p m.call(1)
  s = m.super_method
  p s
  p s&.call(2)
end

[Parent, Kid, Root].each do |k|
  m = [k.method(:read)].first
  p m
  p m.arity
  p m.receiver
  p m.call(3)
  s = m.super_method
  p s
  p s&.arity
  p s&.call(4)
end

p [pass(Parent) { |v| v }.method(:read)].first.super_method.call(5)

# a capture only asked what it is, beside one whose parent is taken
def pick(i) = [Root, Parent, Kid][i]
p pass(pick(2)) { |v| v }.method(:read).arity

# more captures than a handful, each asked for its parent
c1 = [pass(pick(1)) { |v| v }.method(:read)].first
c2 = [pass(pick(1)) { |v| v }.method(:read)].first
c3 = [pass(pick(1)) { |v| v }.method(:read)].first
c4 = [pass(pick(1)) { |v| v }.method(:read)].first
c5 = [pass(pick(1)) { |v| v }.method(:read)].first
c6 = [pass(pick(1)) { |v| v }.method(:read)].first
c7 = [pass(pick(1)) { |v| v }.method(:read)].first
c8 = [pass(pick(1)) { |v| v }.method(:read)].first
c9 = [pass(pick(1)) { |v| v }.method(:read)].first
c10 = [pass(pick(1)) { |v| v }.method(:read)].first
[c1, c2, c3, c4, c5, c6, c7, c8, c9, c10].each { |m| p m.super_method.call(6) }
p c1.super_method.call(7)
p c10.super_method.call(8)

# a class method with no parent anywhere in its chain
class Alone; def self.only = "alone"; end
class Beside; def self.other = 1; end
lone = [pass([Alone, Beside][0]) { |v| v }.method(:only), 1].first
p lone.call
p lone.super_method

# a class under a builtin one, whose class methods have no such name
class Listing < Array; def self.only = "listing"; end
under = [pass([Listing, Beside][0]) { |v| v }.method(:only), 1].first
p under.call
p under.super_method

# one class's parent has no function of its own (it yields); another's parent still answers
class Yielder; def self.give(x) = yield(x); end
class Taker < Yielder; def self.give(x) = "taker #{x}"; end
class Giver; def self.give(x) = "giver #{x}"; end
class Heir < Giver; def self.give(x) = "heir #{x}"; end
p Yielder.give(1) { |x| x + 1 }
gives = [pass([Heir, Taker][0]) { |v| v }.method(:give)].first
p gives.call(2)
p gives.super_method.call(3)

# a parent that calls a class method the class has no other of
class Shelf; def self.label = "shelf"; def self.show = [label, name]; end
class Rack < Shelf; def self.show = "rack"; end
p [pass([Rack, Beside][0]) { |v| v }.method(:show)].first.super_method.call
