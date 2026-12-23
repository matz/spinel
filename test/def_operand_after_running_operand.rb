# A def written as a call's operand, after an operand that runs code, is
# made when its turn comes: the call raising afterwards leaves it made
begin
  protected(("a".dup; :x), def made = 3)
rescue NoMethodError => e
  p e.class
end
p made
begin
  foo(("b".dup; :y), def made2 = 4, ("c".dup; 5))
rescue NoMethodError => e
  p e.args
end
p made2
class K
  begin
    protected(("a".dup; :x), def m = 3)
  rescue NameError => e
    p e.class
  end
  protected(("a".dup; :m), def n = 4)
  def t = [m, K.new.n]
end
p K.new.t
begin
  K.new.n
rescue NoMethodError => e
  p e.message
end
p K.protected_instance_methods.sort
