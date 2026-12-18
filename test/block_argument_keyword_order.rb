class Builder
  attr_reader :result
  def initialize(kw:, &block)
    @result = block.call(kw)
  end
end

def read(kw:, &block)
  block.call(kw)
end

[Builder].each do |k|
  value = 42
  p k.new(kw: value, &(value = 99; proc { |n| n })).result
  p value
end

value = 7
p read(kw: value, &(value = 8; ->(n) { n }))
p value
block = proc { |n| n }
p read(kw: value, &(value = 9; block))
p value
change = proc { value = 10; block }
p read(kw: value, &change.call)
p value

def pair(first, left:, right:, &block)
  p first, left, right
end

a = b = 1
change_both = proc { a = 2; b = 3; block }
pair(a, left: [a], right: b, &change_both.call)
p a, b
pair(a, left: a, right: (a = 4), &(p(:block); block))
