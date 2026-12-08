# slice! in a String subclass returns super's value
class Loud < String
  def slice!(*args)
    r = super
    r ? r.upcase : :none
  end
end
l = Loud.new("hello")
p l.slice!(1)
p l.slice!(0, 2)
p l.slice!(9)
p l
