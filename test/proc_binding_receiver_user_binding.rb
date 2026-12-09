# A class of the program with its own #binding and #receiver: a boxed
# instance of it answers by its methods, where the program also reads a
# proc's binding.receiver.
class Holder
  def binding = self
  def receiver = 42
end
boxes = { h: Holder.new, n: 1 }
p boxes[:h].binding.receiver
p Holder.new.binding.receiver
