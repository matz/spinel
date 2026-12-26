# A computed send may call load_rb, and so does a call the program writes: the
# eval of an interpolation is refused. (CRuby: 3.)
class Loader
  def load(type, f) = send("load_#{type}", f)
  def load_rb(f) = eval("1 + #{f}")
end
l = Loader.new
l.load("rb", "1")
p l.load_rb("2")
