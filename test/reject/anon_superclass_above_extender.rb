# The class which extends the module is below an anonymous one itself. (CRuby prints the anonymous class.)
module CM
  def up = superclass
end
class Plain; end
class Base < Class.new(Plain); extend CM; end
class B < Base; end
p Base.up
