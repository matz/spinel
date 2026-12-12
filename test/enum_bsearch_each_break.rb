enumerator = [0, 1, 3, 4].bsearch
p enumerator.each { |value| unless ARGV.size < 100 then break method(:puts) end; value >= 2 }
p enumerator.each { |value| break 1 if ARGV.size > 99; value >= 2 }
p enumerator.each { |value| break if ARGV.size > 99; value >= 2 }
p enumerator.each { |value| break 99 if ARGV.size > 99; value >= 10 }
p enumerator.each { |value| break if ARGV.size > 99; value >= 10 }

p enumerator.each { |value| break 42 if value == 3; value >= 2 }
p enumerator.each { |value| break if value == 3; value >= 2 }
p enumerator.each { |value| break method(:puts) if value == 3; value >= 2 }.class

p enumerator.each { |value| break 99 if ARGV.size > 99; 3 <=> value }
p enumerator.each { |value| break 99 if ARGV.size > 99; 2 <=> value }
p enumerator.each { |value| break 99 if ARGV.size > 99; 0 <=> value }
p [1, 2, 3, 4, 5, 6, 7].bsearch.each { |value| break 99 if ARGV.size > 99; [true, 1, -1][value % 3] }

p enumerator.each_with_index { |value, idx| value >= 2 }
p enumerator.each_with_index { |value, idx| break 99 if ARGV.size > 99; value >= 2 }
p enumerator.each_with_index { |value, idx| break [value, idx] if value == 3; value >= 2 }

p enumerator.each { |value| break 99 if ARGV.size > 99; next true if value == 3; value >= 2 }
p [].bsearch.each { |value| break 99 if ARGV.size > 99; true }
p [enumerator.each { |value| break :early if value == 3; value >= 2 }, enumerator.each { |value| value >= 2 }]

def run_with_return(e, early)
  e.each { |value| return :ret if early && value == 3; break :brk if ARGV.size > 99; value >= 2 }
end
p run_with_return(enumerator, true)
p run_with_return(enumerator, false)
