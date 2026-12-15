# An initialize_clone or initialize_dup taking **kw is handed the keywords
# the copy passes (freeze: of a clone given one, else none), on a typed or
# boxed receiver, its own or a module's method.
class Pt
  attr_reader :log
  def initialize = @log = []
  def initialize_clone(o, freeze: nil)
    super
    @log += [freeze]
  end
end
class Sub < Pt; end
module M
  def initialize_clone(o, **kw)
    super
    @log += [kw]
  end
end
class Mx < Pt
  include M
end
class Other; end
xs = [Sub.new, Mx.new, Other.new]
p xs[0].clone(freeze: false).log
p xs[0].clone.log
p xs[1].clone(freeze: true).log
p xs[1].clone.log
p((xs[0].clone(freeze: nil).log rescue $!.class))
s = [Sub.new, Other.new][ARGV.size].freeze
p s.clone(freeze: false).frozen?
module M2
  def initialize_clone(o, **kw)
    super
    @log = (@log || []) + [kw]
  end
  def initialize_dup(o, **kw)
    super
    @dl = kw
  end
end
class Mx2
  include M2
  attr_reader :log, :dl
end
mm = Mx2.new
p mm.clone.log, mm.clone(freeze: true).log, mm.clone(freeze: false).log
p mm.dup.dl
f = [true, false, nil][ARGV.size]
p mm.clone(freeze: f).log
p mm.clone(freeze: f).frozen?
