# a program's own Fiber#raise takes the arguments and the block as given
class Fiber
  def raise(*args, &blk) = [args, blk&.call]
end
def m(*a, &b) = Fiber.new { }.raise(*a, &b)
p m(1, 2) { 3 }
p m(4)
