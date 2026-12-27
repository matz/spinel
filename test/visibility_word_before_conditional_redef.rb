# A visibility word on a method a later def under a condition redefines:
# the word edits the version live where it runs, and the redefinition, if
# its branch runs, is public again.
class C
  def b = 2
  private :b
  def b = 3 if ARGV.size > 99
end
p((C.new.b rescue :private))

class D
  def d = 2
end
o = D.new
class D
  private :d
  def d = 3 if ARGV.size > 99
end
p((o.d rescue :private))

class E
  def e = 1
  private :e
  def e = 2 if ARGV.size < 99
end
p((E.new.e rescue :private))
