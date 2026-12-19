# A class method whose body only writes a variable, inside an `ensure`,
# defines nothing, also where a to_s of the program defines something: a
# call of it before its redefinition answers the first definition.
class P
  def to_s = (Object.const_set(:ZZ, 1); "p")
end
class K
  def self.v
    @x ||= 1
  ensure
  end
  v
end
def fk = K.v
p fk
def K.v = 2
p fk

class L
  def self.w
    @y = 3
  ensure
    @z = 4
  end
  w
end
def fl = L.w
p fl
def L.w = 5
p fl
