# A pin of a value that may be nil or a Regexp matches by its === at run time.
r = /a/
r = nil if ARGV.size > 99
case "abc"
in ^r then puts "match"
else puts "no"
end
r = nil if ARGV.size < 99
case "abc"
in ^r then puts "match"
else puts "no"
end
case nil
in ^r then puts "nil pinned"
end
x = [1, :s][ARGV.size]
case 1
in ^x then puts "one"
end
case :t
in ^x then puts "no"
else puts "t"
end
