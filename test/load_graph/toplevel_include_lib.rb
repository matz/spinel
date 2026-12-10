module LibTopMod
  TOP_CONST = :from_lib
  SHARED_CONST = :lib_mod
  def lib_greet = "hi:#{self.class}"
  def tag = :m2
  def chain = "M2->" + super
end

module LibStrPrep
  def upcase = "prep:" + super
end

include LibTopMod
K.include(LibTopMod)
K.prepend(LibTopMod)
String.prepend(LibStrPrep)
