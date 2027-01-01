# A frozen Array raises only if delete would remove an element.
a = [1, nil].freeze
[2, 1, nil].each do |v|
  begin
    p a.delete(v)
  rescue FrozenError => e
    p e.class
  end
end
p a
