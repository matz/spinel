# A conversion can drop the last reference to the original receiver.
class ReplaceReassign
  attr_reader :s
  def initialize
    @s = +"old"
  end
  def to_str
    @s = +"rebound"
    GC.start
    300.times { +"alloc_pressure" }
    GC.start
    +"replacement"
  end
  def run_delete_prefix
    @s.delete_prefix!(self)
    @s
  end
  def run_delete_suffix
    @s.delete_suffix!(self)
    @s
  end
  def run_replace
    @s.replace(self)
    @s
  end
  def run_prepend
    @s.prepend(self)
    @s
  end
end

p ReplaceReassign.new.run_delete_prefix
p ReplaceReassign.new.run_delete_suffix
p ReplaceReassign.new.run_replace
p ReplaceReassign.new.run_prepend
rr_rep = ReplaceReassign.new
rr_rep_orig = rr_rep.s
rr_rep.run_replace
p [rr_rep_orig, rr_rep.s]
rr_pre = ReplaceReassign.new
rr_pre_orig = rr_pre.s
rr_pre.run_prepend
p [rr_pre_orig, rr_pre.s]
