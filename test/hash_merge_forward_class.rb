# A class method and an initializer can both forward the caller's block
# to a multi-source merge. Captures and return belong to that caller.
class Combine
  def self.run(&block)
    {x: 1}.merge({x: 2}, {x: 3}, &block)
  end

  def initialize(&block)
    {y: 1}.merge({y: 4}, {y: 5}, &block)
  end
end

def via_class(&block)
  Combine.run(&block)
end

def via_constructor(&block)
  Combine.new(&block)
end

seen = []
p via_class { |k, old, v| seen << k; old + v }
via_constructor { |k, old, v| seen << k; old + v }
p seen

def leave_early
  via_constructor { |_, old, v| return old if v == 5; old + v }
  :missed
end
p leave_early

# A custom new can forward to a recursive initializer through super.
class Recur
  def self.new(n, &block)
    super(n, &block)
  end

  def initialize(n, &block)
    if n > 0
      Recur.new(n - 1, &block)
    else
      yield n
    end
  end
end

def via_override(&block)
  Recur.new(2, &block)
end

total = 0
via_override { |n| total += n + 5 }
p total

# A constant can hold an object with an ordinary instance method named new.
class Builder
  def new(&block)
    {z: 1}.merge({z: 2}, {z: 3}, &block)
  end
end
BUILDER = Builder.new
def via_object(&block)
  BUILDER.new(&block)
end
via_object { |k, old, v| seen << k; old + v }
p seen
