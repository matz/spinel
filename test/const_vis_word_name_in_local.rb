# private_constant, public_constant and deprecate_constant with the name
# in a local the class body writes once, or in a parenthesized run of
# literals: the word takes the name as with a literal, and a missing
# name raises NameError.
class P
  A = 1
  n = :A
  private_constant n
  begin
    private_constant :Gone
  rescue NameError => e
    p e.message
  end
  g = :Gone
  begin
    private_constant g
  rescue NameError => e
    p e.message
  end
  B = 2
  s = "B"
  private_constant s
  begin
    deprecate_constant((nil; "Gone"))
  rescue NameError => e
    p e.message
  end
  C = 3
  private_constant((nil; :C))
end
begin
  p P::A
rescue NameError => e
  p e.message
end
%w[B C].each do |x|
  begin
    p P.const_get(x)
  rescue NameError => e
    p e.message
  end
end
p P.constants.sort
