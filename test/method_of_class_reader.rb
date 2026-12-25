# `C.method(:name)` binds Module's reader to the class, and so for Class's and Object's readers.
class C
  def self.own = 1
end
module M; end

p C.method(:own).call
p C.method(:name).call, C.method(:to_s).call, C.method(:inspect).call
p C.method(:superclass).call, C.method(:ancestors).call.first
p C.method(:class).call, C.method(:hash).call == C.hash, C.method(:frozen?).call
p C.method(:object_id).call == C.object_id
p M.method(:name).call, String.method(:name).call

m = C.method(:name)
p m.call, m.name, m.arity, m.unbind.class
p C.public_method(:name).call, C.send(:method, :name).call

k = [C, String][ARGV.size]
p k.method(:name).call, k.method(:superclass).call
p [C, M].map { |x| x.method(:name).call }

# the count and the parameters are the reader's: none
class Cn; end
module Mm; end
Sk = Struct.new(:a)
p Cn.method(:name).parameters, Cn.method(:inspect).arity
begin
  Cn.method(:class).call(1)
rescue ArgumentError => e
  puts e.message
end
p Cn.method(:class).call
p Mm.method(:class).()
begin
  p [1].map(&Sk.method(:class))
rescue ArgumentError => e
  puts e.message
end
