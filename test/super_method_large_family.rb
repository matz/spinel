# The saved class still reaches the parent beyond the descriptor specialization limit.
class Root
  def self.read = self
end
class Parent < Root
  def self.read = :parent
end
class Kid1 < Parent; end
class Kid2 < Parent; end
class Kid3 < Parent; end
class Kid4 < Parent; end
class Kid5 < Parent; end
class Kid6 < Parent; end
class Kid7 < Parent; end
class Kid8 < Parent; end
class Kid9 < Parent; end
class Kid10 < Parent; end
class Kid11 < Parent; end
class Kid12 < Parent; end
class Kid13 < Parent; end
class Kid14 < Parent; end
class Kid15 < Parent; end
class Kid16 < Parent; end
class Kid17 < Parent; end
class Kid18 < Parent; end
class Kid19 < Parent; end
class Kid20 < Parent; end
class Kid21 < Parent; end
class Kid22 < Parent; end
class Kid23 < Parent; end
class Kid24 < Parent; end
class Kid25 < Parent; end
class Kid26 < Parent; end
class Kid27 < Parent; end
class Kid28 < Parent; end
class Kid29 < Parent; end
class Kid30 < Parent; end
class Kid31 < Parent; end
class Kid32 < Parent; end
class Kid33 < Parent; end
class Kid34 < Parent; end
p [Parent.method(:read)].first.super_method.call
p [Kid34.method(:read)].first.super_method.call
