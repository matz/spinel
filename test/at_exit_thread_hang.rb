at_exit { puts Thread.new { 1 }.value }
puts "main"
