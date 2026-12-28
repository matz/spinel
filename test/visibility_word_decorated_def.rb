# A visibility word whose argument is a call that a def is written in
# (`private memoize def m`, a decorator's idiom) changes the method the
# call answers: the def's, or another the class defined ahead.
module Memo
  def memoize(name) = name
  def other(name) = :"x_#{name}"
  def twice(name, k = 1) = name
end
class A
  extend Memo
  private memoize def b1 = 1
  private(memoize(def b2 = 2))
  def self.deco(n) = n
  private deco def b3 = 3
  protected memoize def b4 = 4
  def x_b5 = 5
  private other def b5 = 5
  private twice(def b6 = 6, 2)
  private memoize(memoize(def b7 = 7))
  public memoize def b8 = 8
  private (memoize def b9 = 9)
  def k1 = 1
  public private def k2 = 2
  private public :k1
  def go(o) = [b1, b2, b3, o.b4, b6, b7, b9]
end
p A.new.go(A.new)
p A.private_instance_methods(false).sort
p A.protected_instance_methods(false).sort
p A.public_instance_methods(false).sort
begin
  A.new.b1
rescue NoMethodError => e
  puts e.message
end
