# `super` in `freeze` of a reopened String is refused.
class String
  def freeze
    puts "freeze hook"
    super
  end
end
x = "xy".dup.freeze
p x, x.frozen?
