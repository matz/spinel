# A string class_eval in a `class << self` that a method's body opens: the
# def it makes is not compiled, so the statement is refused.
class K
  def go
    class << self
      class_eval "def solo = 7"
    end
    solo
  end
end
p K.new.go
