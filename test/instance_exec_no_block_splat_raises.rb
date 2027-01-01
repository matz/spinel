# The splat of an instance_exec without a block is spread before the missing block raises
def try
  yield
rescue StandardError => e
  puts "#{e.class}: #{e.message}"
end
each_raises = Enumerator.new { |y| y << 1; puts "each"; raise "from each" }
endless = (1..)
floats = (1.5..3)
class Bad
  def to_a = (puts "to_a"; raise "from to_a")
end
boxed = ARGV.empty? ? Bad.new : [1]
flag = ARGV.empty?
try { true.instance_exec(*each_raises) }
try { p flag.instance_exec((puts 1; 1), *each_raises, (puts 2; 2)) }
try { nil.instance_exec(0, *endless) }
try { 5.instance_exec(*floats) }
try { true.instance_exec(*boxed) }
try { true.instance_exec(*[1, 2].each, (puts 3; 3)) }
try { true.instance_exec(*(1..3)) }
