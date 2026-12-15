# A receiverless respond_to?(name), or self.respond_to?(name), with a name the
# run gives, in a class method, a module method or a class body: self is the
# class, and the call answered only for the names the program mentions
# (respond_to?("new") was false).
module M
  def self.go(n) = respond_to?(n)
  def self.helper; end
end
class K
  def self.go(n) = respond_to?(n)
  p respond_to?("ne" + "w")
end
p M.go("help" + "er"), M.go("na" + "me"), M.go("zz" + "z"), K.go("ne" + "w"), K.go("allo" + "cate"), K.go("to_" + "s"), K.go("fr" + "eeze")
class Sub < K
  def self.only; end
end
p Sub.go("on" + "ly"), K.go("on" + "ly"), Sub.go("g" + "o"), K.go("su" + "perclass")
class W
  def self.chk(n, all = false) = self.respond_to?(n, all)
  def self.sec; end
  private_class_method :sec
  def inst(n) = respond_to?(n)
  def im; end
end
p W.chk("se" + "c"), W.chk("se" + "c", true), W.chk(("ch" + "k").to_sym), W.new.inst("i" + "m"), W.new.inst("ne" + "w")
module Mx
  p respond_to?("mod" + "ule_function"), respond_to?("zz" + "top")
end
