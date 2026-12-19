# `super` in `freeze` of a reopened Hash is refused.
class Hash
  def freeze
    puts "freeze hook"
    super
  end
end
x = {a: 1}.freeze
p x, x.frozen?
