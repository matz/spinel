x = false
puts (case x when Integer then "int" when nil then "nil" else "o" end)
y = true
puts (case y when nil then "nil" else "o" end)
z = false
puts (case z when nil then "nil" else "o" end)
