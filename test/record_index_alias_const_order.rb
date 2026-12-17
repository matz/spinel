X = 1
Row = Struct.new(:a, :b)
def Row.method_missing(name,*args) = p(args)
def mutate
  Object.const_set(:X, 2)
  9
end
def invoke
  Row.build(X, mutate)
end
invoke
class << Row
  alias build []
end
p invoke.to_a
