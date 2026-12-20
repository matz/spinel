# A called visibility literal in the receiver of a call with a block, in a
# class body, sets the default for the defs after it, as one in a value does.
def vis(k, m) = k.private_method_defined?(m) ? :private : k.public_method_defined?(m) ? :public : :none
class D
  (-> { private }.call).tap { }
  def c = 3
end
p vis(D, :c)
class E
  (proc { private }.call).tap { }
  def c = 3
end
p vis(E, :c)
class F
  private
  (-> { public }.call).then { |x| x }
  def c = 3
end
p vis(F, :c)
class G
  [(-> { private }.call)].each { |x| x }
  def c = 3
end
p vis(G, :c)
begin
  p D.new.c
rescue NoMethodError
  puts "private"
end
