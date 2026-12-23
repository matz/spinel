# The value of a class definition whose body ends in an instance variable's
# write is refused at compile time. (CRuby prints 1.)
v = proc { class KeptForm; @x = 1; end }
p v.call
