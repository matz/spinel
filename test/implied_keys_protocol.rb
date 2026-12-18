# An object's deconstruct_keys participates only in pattern matching.
class Record
  def deconstruct_keys(keys)
    p keys
    {a: 1}
  end
end
class Bad
  #: (untyped) -> untyped
  def deconstruct_keys(keys)
    p keys
    [1]
  end
end

[Record.new, Bad.new].each do |v|
  begin
    p v.to_h
  rescue NoMethodError
    puts :missing
  end
  begin
    p(case v; in {a:} then a; else :miss; end)
  rescue TypeError => e
    puts e.message
  end
end
