# A class's own initialize beside the copies its included modules give it,
# in a program where another class defines initialize twice: the load record
# marks the name's history replaced, the class's own def takes a version
# spelling, and the synthesized constructor has to call it by that name.
module AR
  module CA
    module DS
      def initialize
        super
        @ds = :ds
      end
    end
    module QC
      def initialize(*)
        super
        @qc = :qc
      end
    end
    class Base; end
  end
end
module AR; module CA; class Base; include DS; end; end; end
module AR; module CA; class Base; include QC; end; end; end
module AR; module CA; class Base
  attr_reader :cfg, :ds, :qc
  def initialize(cfg, logger = nil, opts = nil, extra = nil)
    super()
    @cfg = cfg
    @logger = logger
  end
end; end; end
module AR; module CA; class Lite < Base
  def initialize(...)
    super
    @lite = true
  end
  def lite? = @lite
end; end; end
class Other
  def initialize(a, b, c, d); @a = a; end
  def cfg = @a
end
# an unrelated class whose initialize is defined twice
class Twice
  def initialize(a); @a = a; end
  def initialize(a); @a = a + 1; end
  def a = @a
end
TABLE = { "base" => AR::CA::Base, "lite" => AR::CA::Lite, "other" => Other }
def build(name, *args)
  TABLE.fetch(name).new(*args)
end
o = build("other", 1, 2, 3, 4)
p o.cfg
b = build("base", { db: ":memory:" }, nil, nil, nil)
p [b.cfg, b.ds, b.qc]
l = build("lite", { db: "x" }, nil, nil, nil)
p [l.cfg, l.ds, l.qc, l.lite?]
d = AR::CA::Lite.new({ db: "y" })
p d.cfg
p Twice.new(1).a
