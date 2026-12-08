# Time's civil fields given as Strings are read in base 10, as CRuby's
# rb_str_to_inum(s, 10, TRUE): "08" is 8 (no octal misread), and "0x1" or
# "abc" are Integer()'s ArgumentError.
p Time.utc("2000", "08", "08", "08", "08", "08")
p Time.utc("2000", "09", "09", "09", "09", "09")
p Time.utc("2000", "010", "1")
p Time.utc(" 2000 ", "1_0", "1")
p Time.utc("2000", "feb", "4")
p Time.local("2000", "08", "08").month
p Time.new("2000", "09", "08", "07", "06", 0, "+00:00")
["0x1", "abc", "0b1"].each do |bad|
  begin
    Time.utc("2000", "1", "1", bad)
    puts "no error"
  rescue ArgumentError => e
    puts e.message
  end
end
begin
  Time.utc("2000", "08x")
rescue ArgumentError => e
  puts e.message
end
