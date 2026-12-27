# A bare call of a Kernel function's name that may run ahead of the definition.
# A function of Kernel's that reads the frame it is called in has no second
# spelling for the call that runs before Numeric defines the name.
class Integer
  def given = block_given?
end
p 1.given { }
class Numeric
  def block_given? = 5
end
p 1.given
