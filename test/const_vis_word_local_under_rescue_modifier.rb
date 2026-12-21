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
