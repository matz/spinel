# A module mixed in twice, first under a condition that does not run:
# a later def of the class's own still comes after the module's method.
module M; def v = 1; end
module N; def v = 3; end
class C; extend M if ARGV.size > 99; extend M; end
puts C.v
class << C
  def v = 2
end
puts C.v
class E; include M if ARGV.size > 99; include M; end
puts E.new.v
class E
  def v = 4
end
puts E.new.v
class F; extend M if ARGV.size > 99; extend M; end
p F.respond_to?(:v), F.is_a?(M)
