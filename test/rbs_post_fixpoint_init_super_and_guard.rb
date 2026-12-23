# Late RBS seed settlement in post-fixpoint combined with:
# 1. Subclass initialize calling super(...) with a boxed hash
# 2. Subclass initialize calling bare `super` with a boxed default/reassigned hash
# 3. `def self.new` forwarding a boxed hash via `super(h)`
# 4. Prepended module initialize calling `super(h)`
# 5. `class_eval { new(h) }` from another class's cmethod
# 6. Post-fixpoint nil/is_a? guards whose reads narrow only after late seed settlement
class BaseBox
  # @rbs (Hash[String, String] values) -> void
  def initialize(values)
    @kept = values
    values["k"] = "v"
  end

  def kept = @kept
end

class SubBox < BaseBox
  def initialize(extra, values)
    @extra = extra
    super(values)
  end

  def extra = @extra
end

class BareSuperBox < BaseBox
  def initialize(values = Hash.new("d"))
    super
  end
end

class SelfNewBox
  def self.new(tag, values)
    super(values)
  end

  def initialize(values)
    @kept = values
    values["k"] = "v"
  end

  def kept = @kept
end

module PrepInit
  def initialize(extra, values)
    super(values)
  end
end

class PrepBox
  prepend PrepInit

  def initialize(values)
    @kept = values
    values["k"] = "v"
  end

  def kept = @kept
end

class EvalFactory
  def self.make(h)
    EvalTarget.class_eval { new(h) }
  end
end

class EvalTarget
  def initialize(values)
    @kept = values
    values["k"] = "v"
  end

  def kept = @kept
end

class Holder
  attr_reader :h, :sub

  def initialize
    @h = {}
    @sub = SubBox.new(42, @h)
  end
end

def describe_val(x)
  return "nil" if x.nil?
  return "int:#{x + 1}" if x.is_a?(Integer)
  "other:#{x}"
end

def fill_guarded(x, h)
  return if x.nil?
  h[x] = "v"
end

h = Holder.new
p h.h
p h.sub.kept.equal?(h.h)
p h.sub.extra

bs = BareSuperBox.new
p bs.kept["k"]
p bs.kept["missing"]

sn = SelfNewBox.new(1, Hash.new("sn"))
p sn.kept["k"]
p sn.kept["missing"]

pb = PrepBox.new(1, Hash.new("pb"))
p pb.kept["k"]
p pb.kept["missing"]

et = EvalFactory.make(Hash.new("ev"))
p et.kept["k"]
p et.kept["missing"]

p describe_val(nil)
p describe_val(7)
p describe_val("hi")

gh = {}
fill_guarded(nil, gh)
fill_guarded("a", gh)
p gh

class OptLeadBaseBox
  def initialize(optional = nil, values)
    @opt = optional
    @kept = values
    values["k"] = "v"
  end

  def opt = @opt
  def kept = @kept
end

class OptLeadSubBox < OptLeadBaseBox
  def initialize(values = Hash.new("ol"))
    super
  end
end

ol = OptLeadSubBox.new
p [ol.opt, ol.kept["k"], ol.kept["missing"]]
