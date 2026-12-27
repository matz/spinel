# A program that defines a method named private runs its own.
module H; def hide = private(:b); end
class C
  extend H
  def self.private(*a) = (p [:own, a]; a)
  def b = :b
end
C.hide
p C.new.b
class Oo; include H; def private(*a) = [:inst, a]; end
p Oo.new.hide
