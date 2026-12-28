# The alias and the method after it at the top level
alias old puts
def puts(*a) = old("own", *a)
puts "x"
class Q
  def go = puts("q")
end
Q.new.go
[1].each { puts _1 }
