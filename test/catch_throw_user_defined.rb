class Pt
  def initialize(x) = @x = x
  def show = "pt#{@x}"
end
class Other
  def show = "other"
end
class Runner
  def catch(tag) = Pt.new(1)
  def throw(*) = Pt.new(2)
  def go
    a = catch(:t) { Other.new }
    b = throw(:t, Other.new)
    [a.show, b.show]
  end
end
p Runner.new.go
p catch(:x) { Other.new }.show
