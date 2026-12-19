class Box
  class << (self)
    def first = 1
  end
end

class << ((Box))
  def second = first + 1
end

p Box.first
p Box.second
