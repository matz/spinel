# A call on a class value that the dispatch finds no class method for
# raises NoMethodError naming the receiver as CRuby does: "class X" for a
# class, "module M" for a module.
class Maker
  def self.frob(*a) = a
  def self.[](i) = i
end
module Mod; end
def id(v) = v
p id(Maker).frob(1)
p id(Maker)[2]
[Integer, Mod, Maker].each do |k|
  begin
    p id(k).frob(:a)
  rescue NoMethodError => e
    p e.message
  end
  begin
    p id(k)[3]
  rescue NoMethodError => e
    p e.message
  end
end
