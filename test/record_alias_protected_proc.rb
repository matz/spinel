Row = Struct.new(:x)
class << Row
  alias saved []
  protected :saved
end
pr = proc { Row.saved(7).x }
p Row.instance_exec(&pr)
