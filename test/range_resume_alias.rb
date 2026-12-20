class Range
  def saved_each
    yield 42
  end
  undef each
end

e = (1..3).map
begin; p e.to_a; rescue NoMethodError => ex; p ex.name; end

class Range
  alias each saved_each
end

p e.to_a
