# A program's own gem method keeps its calls.
class Jeweller
  attr_reader :gem
  def initialize = @gem = "ruby"
  def show = gem
end
class Shop
  def gem(name) = "shop #{name}"
  def show = gem("opal")
end
p Jeweller.new.show
p Shop.new.show
p Shop.new.gem("jade")
