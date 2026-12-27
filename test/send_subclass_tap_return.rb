# a return in the block of a call with a receiver leaves the method, so such a
# call keeps Kernel's; so does one where Object defines the name by define_method
class Page
  def go
    self.tap { |x| return 6 }
    1
  end
end
class Home < Page
  def tap = [:own, yield(9)]
end
p Page.new.go, Home.new.go
