# The super of a def at the top level, a method of Object, is Kernel's
# function of the name.
def puts(*a) = super("top", *a)
def format(f, *a) = "F" + super
def sleep(x) = super(0)
def p(x) = super(x + 1)

puts 1
puts format("%d", 3)
puts sleep(100)
p 1
