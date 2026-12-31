# zip with a block and no argument beside a class with a zip of its own
class Own
  def zip = yield(:own)
end
p(Own.new.zip { |x| p x })
p((1..2).zip { |x| p x })
p({ a: 1 }.zip { |x| p x })
p([1, 2].zip { |x| p x })
