# Sixty-six conditional calls used to leave every receiver bound during
# the innermost argument, hiding builtin iterator arms after 64 bindings.
class Tape
  def each_char
    yield "t"
  end
  def each_slice(n)
    yield [n]
  end
end

class Object
  private :equal?
end
class FalseClass
  public :equal?
end

def probe(b, stream, rows)
  b.equal?(b.equal?(b.equal?(b.equal?(b.equal?(b.equal?(
  b.equal?(b.equal?(b.equal?(b.equal?(b.equal?(b.equal?(
  b.equal?(b.equal?(b.equal?(b.equal?(b.equal?(b.equal?(
  b.equal?(b.equal?(b.equal?(b.equal?(b.equal?(b.equal?(
  b.equal?(b.equal?(b.equal?(b.equal?(b.equal?(b.equal?(
  b.equal?(b.equal?(b.equal?(b.equal?(b.equal?(b.equal?(
  b.equal?(b.equal?(b.equal?(b.equal?(b.equal?(b.equal?(
  b.equal?(b.equal?(b.equal?(b.equal?(b.equal?(b.equal?(
  b.equal?(b.equal?(b.equal?(b.equal?(b.equal?(b.equal?(
  b.equal?(b.equal?(b.equal?(b.equal?(b.equal?(b.equal?(
  b.equal?(b.equal?(b.equal?(b.equal?(b.equal?(b.equal?(
    begin
      stream.each_char { |c| p c }
      rows.each_slice(2) { |row| p row }
      true
    end
  ))))))))))))))))))))))))))))))))))))))))))))))))))))))))))))))))))
end

p probe(false, "xy", [1, 2, 3])
p probe(false, Tape.new, Tape.new)
File.open("/dev/null") { |f| p probe(false, f, [4]) }
