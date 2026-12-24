# each of an Enumerator made with a block answers what the block did
e = Enumerator.new { |y| loop { y << 1; y << 2 } }
p(e.each { |x| break x if x == 2 })
e = Enumerator.new { |y| y << 1; :done }
p(e.each { |x| x })
def f(e) = e.each { |x| break x unless x == 1 }
p f(Enumerator.new { |y| y << 1; y << 5 })
p Enumerator.new { |y| loop { y << 1; break } }.each { }
e = Enumerator.new { |y| y << 1; :w }; p e.with_index { }, e.each_with_index { }, e.each_entry { }.equal?(e), e.each_with_object([]) { }
