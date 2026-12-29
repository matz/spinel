# Protocol readers (to_s, inspect) declared through attr_reader / attr_accessor / attr
# in modules and classes: String names, two-argument attr, visibility modifiers,
# Module.new / Class.new blocks, and module_eval / module_exec / class_eval / class_exec.

module MRead
  attr_reader :to_s
end
class PRead
  include MRead
  def initialize(s) = @to_s = s
end

module MStr
  attr_reader "to_s"
end
class PStr
  include MStr
  def initialize(s) = @to_s = s
end

module MAcc
  attr_accessor :to_s
end
class PAcc
  include MAcc
  def initialize(s) = @to_s = s
end

module MAttrTrue
  attr :to_s, true
end
class PAttrTrue
  include MAttrTrue
  def initialize(s) = @to_s = s
end

module MAttrFalse
  attr "to_s", false
end
class PAttrFalse
  include MAttrFalse
  def initialize(s) = @to_s = s
end

MNew = Module.new { attr_reader :to_s }
class PPrep
  prepend MNew
  def initialize(s) = @to_s = s
  def to_s = "class_to_s"
end

module MEval; end
MEval.module_eval { attr_reader :to_s }
class PEval
  include MEval
  def initialize(s) = @to_s = s
end

module MExec; end
MExec.module_exec { attr_reader "to_s" }
class PExec
  include MExec
  def initialize(s) = @to_s = s
end

module MCEval; end
MCEval.class_eval { attr_reader :to_s }
class PCEval
  include MCEval
  def initialize(s) = @to_s = s
end

module MCExec; end
MCExec.class_exec { attr_accessor :to_s }
class PCExec
  include MCExec
  def initialize(s) = @to_s = s
end

CNew = Class.new do
  def initialize(s) = @to_s = s
  attr_reader :to_s
end

module MPub
  private
  public attr_accessor :to_s, :tag
  def secret = :secret
end
class PPub
  include MPub
  def initialize(s, t) = (@to_s = s; @tag = t)
end

module MPriv
  private attr_reader :to_s
  def inner = to_s
end
class PPriv
  include MPriv
  def initialize(s) = @to_s = s
end

module MProt
  protected attr_reader :to_s
  def peer(o) = o.to_s
end
class PProt
  include MProt
  def initialize(s) = @to_s = s
end

module MInsp
  attr_reader "inspect"
end
class PInsp
  include MInsp
  def initialize(s) = @inspect = s
end

module MInspEval; end
MInspEval.module_eval { public attr_reader :inspect }
class PInspEval
  include MInspEval
  def initialize(s) = @inspect = s
end

x = PRead.new("mread")
p [:read, x.to_s, "#{x}"]
puts x
warn x
p [:boxed, [x, PStr.new("mstr"), PPrep.new("mprep"), "a"].map(&:to_s)]

s = PStr.new("str")
p [:str, s.to_s, "#{s}"]
puts s
warn s

a = PAcc.new("acc1")
p [:acc1, a.to_s, "#{a}"]
a.to_s = "acc2"
p [:acc2, a.to_s, "#{a}"]

at = PAttrTrue.new("at1")
p [:at1, at.to_s, "#{at}"]
at.to_s = "at2"
p [:at2, at.to_s, "#{at}"]

af = PAttrFalse.new("af")
p [:af, af.to_s, "#{af}", af.respond_to?(:to_s=)]

pr = PPrep.new("prep")
p [:prep, pr.to_s, "#{pr}"]
puts pr
warn pr

p [:meval, PEval.new("me").to_s, "#{PEval.new("me")}"]
p [:mexec, PExec.new("mx").to_s, "#{PExec.new("mx")}"]
p [:ceval, PCEval.new("ce").to_s, "#{PCEval.new("ce")}"]
cx = PCExec.new("cx1")
p [:cexec1, cx.to_s]
cx.to_s = "cx2"
p [:cexec2, cx.to_s, "#{cx}"]
p [:cnew, CNew.new("cn").to_s, "#{CNew.new("cn")}"]

pb = PPub.new("pub1", :t1)
p [:pub1, pb.to_s, pb.tag, MPub.public_instance_methods(false).sort, MPub.private_instance_methods(false).sort]
pb.to_s = "pub2"
p [:pub2, pb.to_s, "#{pb}"]

pv = PPriv.new("priv")
p [:priv, pv.inner, "#{pv}"]
begin
  pv.to_s
rescue NoMethodError => e
  p [:priv_err, e.message.sub(/ for .*/, "")]
end

pt1 = PProt.new("prot1")
pt2 = PProt.new("prot2")
p [:prot, pt1.peer(pt2), "#{pt1}"]
begin
  pt1.to_s
rescue NoMethodError => e
  p [:prot_err, e.message.sub(/ for .*/, "")]
end

ins1 = PInsp.new("<ins1>")
ins2 = PInspEval.new("<ins2>")
p [:insp, ins1.inspect, ins2.inspect, [ins1, ins2, "a"].map(&:inspect)]
p ins1
p ins2
