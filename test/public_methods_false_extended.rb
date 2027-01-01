# public_methods(false) and its kin on an extended object name the modules it
# is extended with, ahead of its class's own methods: the first entry of a
# name decides its visibility.
class K; def a = 1; def c = 3; private def d = 4; protected def e = 5; end
module M; def b = 2; private def a = 0; protected def c = 0; public def d = 0; def e = 0; end
j = K.new
j.extend(M)
p j.public_methods(false).sort & %i[a b c d e]
p j.protected_methods(false) rescue p $!.class
p j.private_methods(false).grep(/\A[a-e]\z/)
x = K.new
class << x; private def a = 9; end
p x.public_methods(false).sort & %i[a b c d e]

class B
  private
  def a = 1
end
class Under < B
  public :a if ARGV.empty?
end
module Hide
  private
  def a = 2
end
u = Under.new
p u.public_methods(false).include?(:a)
u.extend(Hide)
p u.public_methods(false).include?(:a)
