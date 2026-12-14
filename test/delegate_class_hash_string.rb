require "delegate"

class Registry < DelegateClass(Hash)
  def initialize = super({ "a" => 1 })
end

class Label < DelegateClass(String)
  def initialize = super("abc")
end

r = Registry.new
p r.size
p r["a"]
p r.keys
l = Label.new
p l.size
p l.upcase
p l + "d"
