class LeafPt
  attr_reader :x
  def initialize(x)
    @x = x
  end
end

class OtherLeaf
end

def make_pt(log)
  log << "recv"
  LeafPt.new(1)
end

def pick_cls(log, flag)
  log << "arg"
  flag ? LeafPt : OtherLeaf
end

log = []
p make_pt(log).instance_of?(pick_cls(log, true))
p log

log2 = []
p make_pt(log2).instance_of?(pick_cls(log2, false))
p log2

log3 = []
p make_pt(log3).instance_of?(begin
  log3 << "arg_begin"
  LeafPt
rescue
  OtherLeaf
end)
p log3
