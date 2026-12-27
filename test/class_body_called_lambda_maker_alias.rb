# An alias of lambda to proc runs the block as lambda does.
class D
  class << self
    alias lambda proc
  end
  lambda { private }[]
  def f = 1
end
p D.public_method_defined?(:f)
