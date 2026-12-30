# The first yield returns from the method enclosing the send, including
# when method_missing handles the name.
class Miss
  def method_missing(name, *args) = yield(:missing, name)
end

class Lexer
  def tokens
    yield :x, 10
    yield :y, 20
  end

  def pairs = yield(:p, 5)
end

def first(recv, mid)
  recv.__send__(mid) { |tok, val| return [tok, val] }
  :none
end

[Lexer.new, Miss.new].each do |recv|
  [:tokens, "pairs"].each { |mid| p first(recv, mid) }
end
