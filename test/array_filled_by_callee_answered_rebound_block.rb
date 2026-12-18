# An empty [] ivar a helper pushes an Integer into and answers, where the
# method answering it runs as a block made from a def's &block parameter
# that the def rebinds to a Symbol the run builds: a String pushed
# through that value reaches the ivar.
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

def run(objs, name, &blk)
  blk = name.to_sym
  objs.map(&blk)
end

w = W.new
run([w], "le" + "ak")[0] << "s"
p w.xs
