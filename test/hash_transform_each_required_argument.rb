class Enumerator
  def each(required)
    :noop
  end
end
h = {a: 1}
begin
  h.transform_values!.each { |v| v + 1 }
rescue ArgumentError
  p :arity
end
p h
