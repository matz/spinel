class Object
  define_method(:then) { |&b| [:object, b.call(1)] }
end
class Page
  def go = self.then { |x| 5 }
end
class Home < Page
  def then = [:own, super { 2 }]
end
p Page.new.go
