Row = Struct.new(:count)
Entry = Data.define(:rate)

def echo(value) = value
def build
  empty = echo(nil)
  p Row.new(empty).count
  p Entry.new(rate: empty).rate
end

build
p Row.new(4).count
p Entry.new(rate: 2.5).rate

Outer = Struct.new(:inner)
def nested(value)
  row = Row.new(echo(value))
  outer = Outer.new(row)
  p row.dig(:count), outer.dig(:inner, :count), outer.dig(0, 0)
end

nested(nil)
nested(0)
nested(17)
