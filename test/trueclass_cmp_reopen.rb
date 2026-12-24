class TrueClass
  def <=>(o); 42; end
end
p(true <=> true)
x = true
p(x <=> x)
