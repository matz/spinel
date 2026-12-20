class Range
  def each
    p :walk
    yield 9
  end
end
def value
  raise 'stop'
end
begin
  p (1..3).count(value)
rescue RuntimeError => e
  p e.message
end
def fail_block
  p :block
  raise 'stop'
end
begin
  p (1..3).count(&fail_block)
rescue RuntimeError => e
  p e.message
end
