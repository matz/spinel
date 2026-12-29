class Enumerator
  def size = 99
  puts "setup"
end

e = [[1, 2].each, 2][ARGV.size]
p [:setup, e.size]
