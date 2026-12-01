# Which classes can be on another's chain (--dump-load-record,
# record_class_ancestry_main.rb.load-record, "seen="). A class is on a
# chain only through a superclass, whatever the chain mixes in: A includes
# M, which includes Comparable, a builtin module the program does not
# reopen and so includes no module of the program's; class K may not be on
# A's chain either. Code the record cannot follow, run on K between two
# versions of A#v, does not move A's chain (seen=def#8), nor run on module
# N between two of A#w (seen=def#9); code run on a reopened Object, which
# every class's chain ends in, may (A3#v: seen=unknown), though no
# superclass walk meets it.
module M
  include Comparable
  def <=>(o) = 0
end
class K; end
module N; end
class A
  include M
  def v = 1
  def w = 1
end
puts A.new.v
class K; send(:public); end
class A
  def v = 2
end
puts A.new.v
puts A.new.w
module N; send(:public); end
class A
  def w = 2
end
puts A.new.w

class A3
  include M
  def v = 1
end
puts A3.new.v
class Object; send(:public); end
class A3
  def v = 2
end
puts A3.new.v
