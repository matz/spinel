# A block given to __send__ with a computed name keeps every value the
# program's own method yields when the name can also be a builtin that
# yields one (then, tap).
class Lexer
  def advance
    yield :tINT, 1
    yield nil, 2
  end

  def three
    yield 1, 2, 3
  end
end

def drive(recv, mid)
  out = []
  recv.__send__(mid) do |tok, val|
    out << [tok, val]
  end
  out
end

p drive(Lexer.new, :advance)
p drive("text", :then)
p drive([7, 8], :then)

def drive_opt(recv, mid)
  out = []
  recv.public_send(mid) { |a, b = :d, *r| out << [a, b, r] }
  out
end

p drive_opt(Lexer.new, :three)
p drive_opt(Lexer.new, :advance)
p drive_opt([5, 6, 7], :tap)
p drive_opt(9, :then)
