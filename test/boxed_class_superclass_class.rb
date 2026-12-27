# a class method superclass which answers a Class, beside classes without one
class P; def self.superclass = String; end
class R; end
BX = [P, R, Integer]
p BX[0].superclass
p BX[1].superclass
p BX[2].superclass
