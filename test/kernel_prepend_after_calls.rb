# Calls of a function of Kernel's before a module that defines it is prepended run Kernel's own, and later ones run the module's.
def early(x) = format("%d", x)
def e2 = puts("e2")
p early(1) # Kernel's
e2
module N
  def format(*a)
    "n:" + super
  rescue ArgumentError => e
    "bad"
  end
  def puts(a = "none", *b)
    return if a == "skip"
    super("n:")
    super
  end
  def Integer(x) = x.to_i + 1
  def other = 5
end
module Kernel; prepend N; end
p early(1), early("z")
e2
puts "skip"
puts
p Integer("3"), 3.other
