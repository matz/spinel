# `super` in `itself` of a reopened String is refused.
class String
  def itself
    super
  end
end
x = "s".dup.itself
p x, x.upcase
