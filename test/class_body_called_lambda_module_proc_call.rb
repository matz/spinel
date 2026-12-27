# A Proc class in a module is the program's own class, not Proc, so its call
# does not stop .call: the word applies. A const_set of another name and a
# send of a computed name with one argument set no constant named M or Proc.
module M
  class Proc
    def call(*) = :mine
  end
end
Object.const_set(:LIMIT, 3)
m = :to_s
p 1.send(m), LIMIT
class B
  -> { private }.call
  def g = 1
end
p B.public_method_defined?(:g)
