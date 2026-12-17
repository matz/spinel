# A class body's own method list leaves out the methods a later reopening
# defines, also where the program lists the methods of a class held in a
# local.
class K
  def a = 1
  p instance_methods(false).sort
  p K.public_instance_methods(false).sort
end
class K
  def b = 2
  attr_reader :c
  p instance_methods(false).sort
end
class J
  def x = 1
  p instance_methods(false).size
end
class J
  def y = 2
end
k = K
k = "s" if ARGV.size > 99
p k.instance_methods(false).sort
j = J
p j.public_instance_methods(false).size
