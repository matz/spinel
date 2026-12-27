# `yield` on a Proc runs the proc's body: it sends neither `call` nor `[]`,
# so a program that redefines both does not answer for it.
class Proc
  def call(*) = "own call"
  def [](*) = "own []"
end
def via(&blk) = blk.yield(3)
p proc { 42 }.yield
p via { |a| a * 2 }
p proc { 42 }.call
p proc { 42 }[]
