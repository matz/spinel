class P
  attr_reader :v
  def initialize = @v = 1
end
class D < P; end
class P
  def v = 40
end
p D.new.v
p P.new.v
