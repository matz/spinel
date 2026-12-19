class Keywords
  def initialize(option: 0)
  end
end

def instantiate(k, ...)
  k.new(...)
end

def relay(k, ...)
  instantiate(k, ...)
end

[String].each do |k|
  p relay(k, "hi", capacity: 3)
end

def prefixed(k, ...)
  k.new("first", ...)
end

def outer(k, ...)
  prefixed(k, ...)
end
p outer(String, capacity: 4)

class Sub < String
end
p outer(Sub).to_s
