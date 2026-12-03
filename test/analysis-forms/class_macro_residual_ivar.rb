# A class-body macro whose statements write the class's own instance
# variables: self is the same class in the macro's frame as in the body, so
# the statements stay as written and each call's writes land in turn.
module Reg
  def self.mk(n)
    @last = n
    @all ||= []
    @all << n
    define_method(n) { 1 }
  end
  mk :a
  mk :b
  def self.last = @last
  def self.all = @all
end
p Reg.last, Reg.all
class C
  def self.cnt(n)
    @count = (@count || 0) + 1
    define_method(n) { n }
  end
  cnt :x
  cnt :y
  def self.count = @count
end
p C.count, C.new.y
