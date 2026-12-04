# A conditional require places its file's definitions as may-versions:
# when the branch does not run, calls raise NoMethodError (or NameError for
# bare top-level calls) and presence readers / method lists omit them; when
# the branch runs, they answer as in CRuby.
def err(e = $!) = e.is_a?(NameError) ? [e.class, e.name] : e.class

class CondReqInst
  def initialize(x)
    @absent_x = x
    @loaded_x = x
  end
end

class CondReqAlways
  def shared_m = :always
end

class CondReqOther; end

module CondReqMod; end
class CondReqInc
  include CondReqMod
end

CondReqPt = Struct.new(:x, :y)
CondReqData = Data.define(:x, :y)

if ARGV.size > 0
  require_relative "cond_require_methods_absent_lib"
end
if ARGV.size == 0
  require_relative "cond_require_methods_loaded_lib"
end

o = CondReqInst.new(5)
p((o.absent_m rescue err))
p((CondReqInst.absent_cm rescue err))
p((o.absent_x rescue err))
p((begin; o.absent_y = 7; rescue; err; end))
p((o.absent_dm rescue err))
p((o.nested_absent rescue err))
p((cond_req_absent_top rescue err))
p CondReqAlways.new.shared_m
p((CondReqOther.new.shared_m rescue err))
p((CondReqInc.new.mod_absent rescue err))
p(([1, 2].cond_req_absent_ext rescue err))
p((CondReqPt.new(2, 3).total_absent rescue err))
p((CondReqData.new(2, 3).total_absent rescue err))

p o.respond_to?(:absent_m)
p CondReqInst.respond_to?(:absent_cm)
p CondReqInst.method_defined?(:absent_m)
p CondReqInst.instance_methods(false).include?(:absent_m)
p CondReqInst.singleton_methods(false).include?(:absent_cm)

p((o.loaded_m rescue err))
p((CondReqInst.loaded_cm rescue err))
p((o.loaded_x rescue err))
p((begin; o.loaded_y = 8; o.loaded_y; rescue; err; end))
p((o.loaded_dm rescue err))
p((cond_req_loaded_top rescue err))
p((CondReqInc.new.mod_loaded rescue err))
p(([1, 2].cond_req_loaded_ext rescue err))
p((CondReqPt.new(2, 3).total_loaded rescue err))
p((CondReqData.new(2, 3).total_loaded rescue err))

p o.respond_to?(:loaded_m)
p CondReqInst.respond_to?(:loaded_cm)
p CondReqInst.method_defined?(:loaded_m)
p CondReqInst.instance_methods(false).include?(:loaded_m)
p CondReqInst.singleton_methods(false).include?(:loaded_cm)
