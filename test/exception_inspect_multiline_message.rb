begin
  raise "multi\nline"
rescue => e
  p e.inspect
  p e
end
p RuntimeError.new("RuntimeError"), RuntimeError.new(""), RuntimeError.new("one line")
p RuntimeError.new("a\nb"), RuntimeError.new("é\n\e"), StandardError.new("x\n"), ArgumentError.new("\"q\"\n")
class LinesError < StandardError
  def to_s = "q\nr"
end
p LinesError.new
class CodeError < StandardError
  def initialize(code)
    @code = code
    super("code\n#{code}")
  end
end
p CodeError.new(7)
p [RuntimeError.new("a\nb")], {k: KeyError.new("1\n2")}
puts "#{RuntimeError.new("s\nt").inspect}!"
