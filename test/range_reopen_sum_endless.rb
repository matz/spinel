# A reopened Range#sum calling super walks an endless Range lazily when a
# block breaks.
class Range
  def sum(init = 0)
    super
  end
end

p [:break_int, (1..).sum { break 7 }]
p [:break_int_3, (1..).sum { |i| break i if i == 3; i }]
p [:break_int_init, (1..).sum(10) { break 7 }]
p [:break_str, ("a"..).sum("") { break "z" }]
p [:break_str_c, ("a"..).sum("") { |s| break s if s == "c"; s }]
p [:finite_int, (1..4).sum, (1..4).sum(10), (1..4).sum { |i| i * 2 }]
p [:finite_str, ("a".."c").sum(""), ("a".."b").sum("") { |s| s * 2 }]
p [:empty, (10..5).sum, (1...1).sum(5)]

begin
  (..10).sum { break 7 }
rescue TypeError => e
  puts "TypeError: #{e.message}"
end
