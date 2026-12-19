class StandardError
  def message(x = "parent", &block)
    x
  end
end
class TypeError
  def message
    x = "before"
    super(x, &(x = "after"; p x; nil))
  end
end
p TypeError.new("t").message
