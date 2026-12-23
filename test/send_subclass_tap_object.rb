# Object's own tap, written after the classes, is nearer than Kernel's
class Page
  def go = tap { |x| 5 }
end
class Home < Page
  def tap = [:own, yield(9)]
end
class Object
  def tap = [:object, yield(1)]
end
p Page.new.go
