a = [1, 2, 3]
a.map! { |x|
  if x == 100
    next 100
  elsif x == 2
    next nil
  end
  x * 10
}
p a
