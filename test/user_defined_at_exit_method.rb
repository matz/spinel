def at_exit(&b) = puts("custom at_exit")
at_exit { puts "x" }
puts "end"
