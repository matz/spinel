# A receiverless `include` in a class method's body mixes the module in
# only when the method runs, into the class the method runs on. Of a module
# that defines methods it is refused at compile time: the class table held
# none of them, so each call raised NoMethodError where CRuby prints 2.
module Greet
  def hi(x) = x + 1
end
class Host
  def self.setup
    include Greet
  end
end
Host.setup
p Host.new.hi(1)
