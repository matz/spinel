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

class Thread
  class << (self)
    def start = :custom
  end
end

p Thread.start
