# A module an object is extended with sets a name's visibility by a word the
# run does not reach: public_methods(false) and its kin keep the name as it
# was, the class's public method of the name too. The module's other methods
# are listed.
module Shut
  def m = 1
  private :m if ARGV.size > 0
  def stable = 0
end
module Inner
  def q = 1
  private :q if ARGV.size > 0
end
module Outer; include Inner; end
class K
  def m = 2
  def q = 2
  def n = 3
end
a = K.new
a.extend(Shut)
p a.public_methods(false).sort & %i[m n q stable]
p a.private_methods(false) & %i[m n q stable]
b = K.new
b.extend(Outer)
p b.public_methods(false).sort & %i[m n q]
p b.private_methods(false) & %i[m n q]
