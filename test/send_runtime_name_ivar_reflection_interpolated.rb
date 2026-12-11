# A send whose name the program interpolates from a piece that begins an
# ivar reflection's name ("instance_#{kind}") finds that reflection.
class Box
  def initialize = (@v = 1)
end
def reflect(o, kind, *args) = o.public_send("instance_#{kind}", *args)
b = Box.new
p reflect(b, "variables")
p reflect(b, "variable_get", :@v)
p reflect(b, "variable_set", :@v, 5)
p reflect(b, "variable_get", :@v)
p reflect(b, "variable_defined?", :@w)
p((reflect(b, "of?", Box) rescue $!.class))
