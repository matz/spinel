# A method that runs its block with instance_eval(&block) and also calls
# itself with no block: the block's value and the instance's ivars.
class Counter
  def initialize
    @n = 0
  end
  def get = @n
  def with(&block)
    with() if ARGV.size > 99; instance_eval(&block)
  end
end
c = Counter.new
c.with do
  @n = @n + 3
end
p c.get
x = c.with { @n = 7 }
p x

class Reader
  def initialize = @n = 5
  def with(&block)
    with { } if ARGV.size > 99; instance_eval(&block)
  end
end
Reader.new.with do
  p @n
end
