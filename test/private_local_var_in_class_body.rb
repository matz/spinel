class A
  def m = 1
  n = :m
  private(n)
end
p((A.new.m rescue $!.class))
