# `x&.take(tag)` on a value of any class, `take` a method of several classes with
# different answers and of the builtin collections: the call answers what the
# class at run time does, not an Array.
class Counter
  def initialize = @left = 9
  def take(n) = @left -= n
end

class Pile
  def initialize = @got = []
  def take(n) = @got << n
end

class Label
  def take(n) = "label #{n}"
end

class Quiet
  def take(n)
    @n = n
    nil
  end
end

def drop_answer(v)
  case v
  when Integer then 0
  else v&.take(2)
  end
  :done
end

vals = [Counter.new, Pile.new, Label.new, Quiet.new, [4, 5, 6], {a: 1, b: 2, c: 3}, nil]
vals.each { |v| p v&.take(2) }
vals.each { |v| p drop_answer(v) }
got = vals.map { |v| v&.take(1) }
p got
p vals.last&.take(1)
