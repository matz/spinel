class A
  def f(a, b) = [a, b]
  def go = f(@@nope, puts("second") || 2)
end
begin; A.new.go; rescue NameError => e; puts e.class; end
