# A define_singleton_method that the class's singleton includes is the class's, and not its instances'
module Own
  def define_singleton_method(name, &b) = [name, b.call]
end
class Both
  class << self
    include Own
  end
  p define_singleton_method(:x) { 1 }
  def install(go) = go ? define_singleton_method(:value) { 7 } : :none
end
p Both.new.install(false)
