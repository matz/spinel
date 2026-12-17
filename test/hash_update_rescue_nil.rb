# The rescue arm alone makes this conflict result nullable.
h = {1 => 1, 2 => 2}
p h.update({1 => 3, 2 => 6}) { |k, x, y|
  begin
    raise if k == 1
    8
  rescue
    nil
  end
}
