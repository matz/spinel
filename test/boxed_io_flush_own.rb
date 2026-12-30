# A user-defined flush can return a different type.
class Lines
  def initialize = @lines = []
  def <<(line) = (@lines << line; self)
  def flush = @lines.size.tap { @lines.clear }
end
class Tee
  def flush = $stdout
end

lines = Lines.new << "a" << "b"
[$stdout, lines, Tee.new].each do |out|
  answer = out.flush
  p answer.equal?($stdout), answer == 2
end
