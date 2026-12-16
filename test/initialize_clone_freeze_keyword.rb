# clone(freeze: true / false) hands initialize_clone its freeze: keyword, as
# CRuby does; a clone with no keyword leaves the default.
class Pt
  attr_reader :log
  def initialize = @log = []
  def initialize_clone(o, freeze: nil) = (super; @log += [freeze])
end
p Pt.new.clone(freeze: false).log, Pt.new.clone(freeze: true).log, Pt.new.clone.log
class Pt2
  attr_accessor :v, :log
  def initialize(v) = (@v = v; @log = [])
  def initialize_copy(o) = (super; @log = [:copy])
  def initialize_dup(o) = (super; @log << :dup)
  def initialize_clone(o, freeze: nil) = (super; @log << [:clone, freeze])
end
a = Pt2.new(1)
p a.dup.log, a.clone.log, a.clone(freeze: false).log, a.clone(freeze: true).frozen?
