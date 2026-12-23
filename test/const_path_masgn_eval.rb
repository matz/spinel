# a constant written by a multiple assignment or a String class_eval is no
# miss for const_missing
class K
  def self.const_missing(n) = "missing #{n}"
  X, Y = 1, 2
  a, W = 1, 2
  (P, Q), Z = [1, 2], 3
  class_eval "V = 3"
  def x = [self.class::X, self.class::Y, self.class::W, self.class::Z, self.class::P, self.class::V]
end
class Sub < K; end
p K.new.x, Sub.new.x
