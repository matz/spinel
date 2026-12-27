# A send that hands on through a Proc held in a constant still runs the
# declaration: Spinel keeps the rewrite.
F = ->(receiver, *args) { receiver.__send__(*args) }
G = proc { |receiver, args| receiver.__send__(*args) }
def send(*args)
  if args[0] == :attr_reader
    G === [self, args]
  else
    F[self, *args]
  end
end
class A
  send(:attr_accessor, :v)
end
module M
  send(:attr_reader, :w)
end
p A.method_defined?(:v)
p M.method_defined?(:w)
a = A.new
a.v = 3
p a.v
