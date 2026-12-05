# A subclass's method-body `extend` stands in front of a class method it
# inherits; until the body runs, a call runs the inherited one as CRuby does:
# - a parent's class method a word in a method body makes private
#   (`private_class_method` run by a class method) stays private: the call
#   raises NoMethodError and respond_to? answers false;
# - a parent's `class << self` attr_reader reads the subclass's own
#   class-level @ivar, and the extend's method answers once the body has run;
# - so does a parent's class method that reads a class-level @ivar.
class D
  def self.tok = :d
  def self.hide = (private_class_method :tok; nil)
end
module Tok
  def tok = :ext_tok
end
class E < D
  def self.arm
    extend Tok
    nil
  end
end
D.hide if ARGV.size < 5
p [E.respond_to?(:tok), (E.tok rescue $!.class), D.respond_to?(:tok), E.send(:tok)]
begin
  E.tok
rescue NoMethodError => e
  puts e.message
end
E.arm
p [E.respond_to?(:tok), E.tok, D.respond_to?(:tok), (D.tok rescue $!.class)]

class R
  class << self
    attr_reader :val
  end
  @val = 1
end
module Val
  def val = :ext_val
end
class S < R
  @val = 2
  def self.arm
    extend Val
    nil
  end
end
p [S.val, R.val]
S.arm
p [S.val, R.val]

class Iv
  def self.lvl = @lvl
  @lvl = 1
end
module Lvl
  def lvl = :ext_lvl
end
class Sub < Iv
  @lvl = 2
  def self.arm
    extend Lvl
    nil
  end
end
p [Sub.lvl, Iv.lvl]
Sub.arm
p [Sub.lvl, Iv.lvl]
