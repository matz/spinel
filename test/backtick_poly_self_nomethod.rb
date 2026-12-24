class A
  def `(c) = "A"
end
class B; end
def run(o) = o.instance_eval { `echo x` }
p run(A.new)
p run(B.new)
