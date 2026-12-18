Row = Struct.new(:x)
def invoke(suffix)
  p Row.send("buil#{suffix}", 1)
rescue NoMethodError => e
  p :missing
end
invoke("d")
def Row.build(n) = n + 4
invoke("d")
class << Row
  alias build []
end
invoke("d")
