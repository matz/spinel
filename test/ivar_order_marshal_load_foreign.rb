# Marshal.load of a dump written in another order (@b first) for a class
# whose one initialize assigns @a then @b: the loaded object keeps the
# dump's order, new ones initialize's. (The program dumps an A too.)
class A
  def initialize = (@a = 1; @b = 2)
  def ab = [@a, @b]
end
p Marshal.dump(A.new)
l = Marshal.load("\x04\bo:\x06A\a:\a@bi\a:\a@ai\x06".b)
p l.instance_variables, l.ab, A.new.instance_variables
