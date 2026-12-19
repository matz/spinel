class Converter
  def to_proc(*)
    p :converted
    proc { p :called }
  end
end

class Broken
  def to_proc
    raise "block conversion"
  end
end

def many
  p :many
  [1, 2, 3]
end

value = Converter.new
begin
  Array.new(*many, &value)
rescue => error
  p error.class
end

begin
  Hash.new(*many, &Converter.new)
rescue => error
  p error.class
end

begin
  Array.new(*many, &Broken.new)
rescue => error
  p error.message
end

# Each arm needs its own block operand for the conversion rewrite.
def one = [1]
def none = []
p Array.new(*one, &value)
p Hash.new(*none, &value)[:key]
