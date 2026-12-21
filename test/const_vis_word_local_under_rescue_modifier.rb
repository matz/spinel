class P
  A = 1
  B = 2
  n = :A
  private_constant n rescue p $!.message
  deprecate_constant((nil; "Gone")) rescue p $!.message
  g = "Gone2"
  private_constant g rescue p $!.message
  private_constant((nil; :B)) rescue p $!.message
end
p((P::A rescue $!.message))
p((P::B rescue $!.message))

# The word under many single-statement begins.
class Q
  A = 1
  n = "A"
  begin; begin; begin; begin; begin; begin; begin; begin; begin; begin; begin; begin; begin; begin; begin; begin; begin; private_constant n; end; end; end; end; end; end; end; end; end; end; end; end; end; end; end; end; end
end
p((Q::A rescue $!.class))
