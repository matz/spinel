Thread.new do
  names = { "a" => 1, "b" => 2, "c" => 3 }
  names.delete("b")
  names["b"] = 4
  p names.to_a

  mixed = { :a => 1, 2 => "b", "c" => 3 }
  mixed.delete(2)
  mixed[2] = "d"
  p mixed.to_a
  p mixed.shift
  p mixed.values
end.value
