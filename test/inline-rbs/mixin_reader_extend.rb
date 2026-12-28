# A --rbs return signature on a module's reader that a class extends, beside
# the class's instance variable of the same name with another type: the
# reader's ivar is the class object's, and the class lays out both variables
# from one type, so the signature does not type them and the program runs.
module M
  def items = @items
end
class C
  extend M
  @items = ["a"]
  def initialize = @items = [1]
  def own = @items
end
p C.new.own
