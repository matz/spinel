def Object.ready?(name) = require_relative("sub")
class Base
  Object.ready?(:save)
  def save = "base save"
end
