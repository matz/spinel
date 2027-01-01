class Thread
  class << self
    def handle_interrupt(mask) = [mask, yield(1, 2)]
  end
end

def pair(&block) = Thread.handle_interrupt(:m, &block)
p pair { |a, b| [a, b] }
p pair { |*a| a }
x = 0
p pair { |a, b| x = a + b }, x
