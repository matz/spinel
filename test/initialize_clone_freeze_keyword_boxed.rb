# clone(freeze: ...) on a receiver held boxed hands the class's
# initialize_clone its freeze: keyword, or the keyword's default without one.
class Pt
  attr_reader :log
  def initialize = @log = []
  def initialize_clone(o, freeze: nil)
    super
    @log += [freeze]
  end
end
class Qt
  attr_reader :log
  def initialize = @log = []
  def initialize_clone(o, freeze: true)
    super
    @log += [freeze]
  end
end
class Other; end
xs = [Pt.new, Qt.new, Other.new]
[xs[0], xs[1]].each do |x|
  p x.clone(freeze: false).log
  p x.clone(freeze: true).log
  p x.clone.log
  p x.dup.log
end
p xs[2].clone(freeze: false).frozen?
f = [Pt.new, Other.new].first.freeze
c = f.clone(freeze: false)
p c.frozen?, c.log
c = f.clone
p c.frozen?, c.log
