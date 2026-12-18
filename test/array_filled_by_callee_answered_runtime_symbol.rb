# An empty [] ivar a helper pushes an Integer into and answers, where the
# method answering the helper's value runs as a block made from a Symbol
# the run builds: a String pushed through that value reaches the ivar.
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
[w].map(&name.to_sym)[0] << "s"
p w.xs
