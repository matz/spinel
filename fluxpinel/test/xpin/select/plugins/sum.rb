# The value of the last statement is not the value of the load.
puts "sum: #{[1, 2, 3].sum { |v| Counter.new(v).after(v) }}"
:the_last_value
