require "date"
r = Date.new(2024, 1, 1)..Date.new(2024, 1, 10)
p (r % 3).inspect.end_with?(":%(3)>")
p (r % 3).inspect.end_with?(":step(3)>")
