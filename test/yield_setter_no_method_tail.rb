# A block ending in a setter no method answers raises NoMethodError, beside
# blocks of the same method that answer a typed value.
def ints
  p yield
rescue NoMethodError => e
  puts e.message
end
ints { [1, 2] }
ints { nil.a = 1 }
ints { nil.a = [1] }

def words
  p yield
rescue NoMethodError => e
  puts e.message
end
words { "s" }
words { 5.label = "x" }

def number
  p yield + 1
rescue NoMethodError => e
  puts e.message
end
number { 2 }
number { x = nil; x.a = 3 }

class Box
  attr_reader :w
  class << self
    def keep(n) = @w = n
    def w = @w
  end
end
class Small < Box
  keep :a
end
class Large < Box
  keep "q"
end
def held
  p yield
rescue NoMethodError => e
  puts e.message
end
held { [Small.w, Large.w] }
held { Small.new.w = 1 }
