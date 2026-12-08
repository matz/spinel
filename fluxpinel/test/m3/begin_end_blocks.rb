# BEGIN { } runs before the first statement, in the scope of the top
# level. END { } is a hook of at_exit that its statement registers once.
puts "main 1"
BEGIN { puts "begin 1"; $b = 1; x = 5 }
p $b, x
BEGIN { puts "begin 2" }
3.times { |i| END { puts "end in loop #{i}" } }
y = 9
END { puts "end A"; p y }
at_exit { puts "at_exit B" }
def m
  z = 4
  END { puts "end in method #{z}" }
end
m
m
END { puts "end C" }
w = (END { 8 }; 3)
p w
puts "main last"
