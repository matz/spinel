class K
  def hi = "orig"
end
module M
  def hi = "M"
end
p K.new.hi
K.prepend(M)
p K.new.hi
