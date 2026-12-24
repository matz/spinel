class Stamp < Time
  def to_s = "STAMP"
end
a = Stamp.at(0).utc
puts a
puts "#{a}"
print a, "\n"
puts [a]
$stdout.puts a
$stdout << a << "\n"
puts a.to_s
