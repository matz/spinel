def f(x)
  case x
  when Integer then "int"
  when nil then "nil"
  else "o"
  end
end
puts f(false), f(1)
