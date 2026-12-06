x = String.class_eval do
  def hi = "hi #{self}"
end
p x
p "a".hi
p(Array.class_eval { 1 })
p [String.module_eval { 2 }][0]
h = { k: Integer.class_eval { 3 } }
p h
class C; end
y = C.class_eval do
  def hello = "hello"
end
p y
p C.new.hello
def m
  Integer.class_eval do
    def twice = self * 2
  end
end
p m
p 4.twice
p [C.module_eval { def b = 2 }]
