# `super` in `freeze` of a reopened Array is refused.
class Array
  def freeze
    puts "freeze hook"
    super
  end
end
x = [1, 2].freeze
p x, x.frozen?
