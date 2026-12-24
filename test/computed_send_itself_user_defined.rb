class A; def itself = :custom_itself; end
class B; end
def call(o, n) = o.send(n)
[A.new, B.new].each { |o| puts call(o, :itself).class }
