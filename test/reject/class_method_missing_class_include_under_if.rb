# K.x answers with Object's public x on a run where the include into Class
# does not run, and goes to method_missing on a run where it does: the private
# x of Q stands first on the class object's lookup path. Spinel cannot follow
# both, so it refuses the call.
class K
  def self.method_missing(n, *a) = "mm:#{n}"
  def self.respond_to_missing?(*) = true
end
class Object; def x = "o"; end
module Q; private def x = "q"; end
class Class; include Q if ARGV.size > 5; end
puts K.x
