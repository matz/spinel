END { puts "END1" }
at_exit { puts "at_exit" }
END { puts "END2" }
puts "main"
