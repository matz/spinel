Row = Struct.new(:x)
def Row.wrap
  send(:sqrt, 4)
rescue NoMethodError => e
  [e.name, e.args, e.receiver]
end
p Row.wrap

class Other
  def sqrt(x) = x + 1
end
class << Row
  alias sqrt []
  def rebound
    Other.new.instance_eval { send(:sqrt, 3) }
  end
end
p Row.wrap.x
p Row.rebound
