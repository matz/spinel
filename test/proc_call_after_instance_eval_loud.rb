pr = proc { upcase }
def upcase = "main-upcase"
class Foo; end
p Foo.new.instance_eval(&pr)
p pr.call
p "x".instance_eval(&pr)
