# An iterator's block inside a literal's element, a call's receiver or an
# argument's receiver: it runs where the statement stands, again on each
# turn, so a call ahead of a def in it meets the method before the def on
# the first turn.
module M
  def v = 1
end
class C
  extend M
end
class Box
  def initialize(v) = @v = v
  def v = @v
end
Box.new(2.times do
  puts C.v
  def C.v = 2
end).v

class D
  def self.w = 1
end
x = [2.times { puts D.w; def D.w = 2 }]

class E
  def self.w = 1
end
h = {a: 2.times { puts E.w; def E.w = 2 }}

class F
  def self.w = 1
end
puts [2.times { puts F.w; def F.w = 2 }].size

class G
  def self.w = 1
end
p(Box.new(3.times { puts G.w; def G.w = 3 }).class)
