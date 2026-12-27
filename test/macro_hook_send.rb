# An extended hook writing the state through a send on the class: a later
# macro reading it is left as written, a run-time public_send over the class's
# methods.
module Consts
  def kind(k) = (@kind = k)
  def self.extended(b) = b.send(:kind, :box)
  def constant(c)
    const_set(c, public_send(["calc", @kind, c.to_s.downcase].compact.join("_")))
  end
end
class Calc
  extend Consts
  def self.calc_size = 1
  def self.calc_box_size = 2
  constant :SIZE
end
p Calc::SIZE
