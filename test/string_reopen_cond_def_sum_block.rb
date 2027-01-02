# String#sum ignores a block: under a reopened String's conditional def that did
# not run, `sum { }` still gives the checksum.
class String
  if ARGV.size > 3
    def sum = :own
  end
end
class Sub < String
  def hi = :hi
end
def f(s) = s.sum { 1 }
p 'abc'.sum { 1 }
p f('abc')
p f(Sub.new("abc"))
x = [Sub.new("ab"), "xy"][ARGV.size]
p x.sum { 1 }
