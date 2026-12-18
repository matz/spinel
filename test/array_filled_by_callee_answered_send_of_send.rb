# An empty [] ivar a helper pushes an Integer into and answers, where the
# method answering the helper's value is reached by a send whose literal
# name is itself a send: a String pushed through that value reaches it.
def add(list)
  list << 1
  list
end

class W
  attr_reader :xs

  def initialize
    @xs = []
  end

  def leak = add(@xs)
end

w = W.new
name = "le" + "ak"
w.send(:public_send, name) << "s"
p w.xs
