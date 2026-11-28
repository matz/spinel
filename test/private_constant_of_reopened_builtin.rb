# a private_constant of a builtin class, read bare from a method the program adds
# to that class: the read is lexical and answers, as CRuby's does; the read from
# outside (Integer::TABLE) is still the NameError. The desugar that qualifies the
# bare read (Integer::TABLE) made it look like an outside read, which raised.
class Integer
  TABLE = [10, 20, 30]
  private_constant :TABLE
  def lookup = TABLE[self]
end
p 1.lookup
class Foo
  T = [1, 2]
  private_constant :T
  def get = T[1]
end
p Foo.new.get
begin
  p Integer::TABLE
rescue NameError => e
  puts e.message
end
