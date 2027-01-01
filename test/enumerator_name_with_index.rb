class CursorName
  def to_str = "each"
end
def walk(name)
  seen = []
  e = [1, 2].enum_for(name)
  e.with_index(4) { |*args| seen << args }
  p seen, e.next
rescue StandardError => error
  p error.class
end
walk(CursorName.new)
walk(:each)
walk(1)
