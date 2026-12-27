# a redo in the block runs the block again, which a def's yield does not, so
# the call keeps Kernel's
class Page
  def go
    n = 0
    self.tap { |x| n += 1; redo if n < 3 }
    n
  end
end
class Home < Page
  def tap = [:own, yield(9)]
end
p Page.new.go, Home.new.go
