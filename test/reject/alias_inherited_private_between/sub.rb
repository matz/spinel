class Sub < Mid
  class << self
    alias saved foo
  end
end
