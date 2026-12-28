# A Class.new in a begin that a `retry` runs again makes a class, and runs its body, each time.
$seen = []
tries = 0
begin
  tries += 1
  Class.new { $seen << :made }
  raise "again" if tries == 1
rescue RuntimeError
  retry
end
p $seen.length

tries = 0
made = []
begin
  tries += 1
  k = Class.new do
    def hi = "hi"
  end
  made << k
  raise "again" if tries < 3
rescue RuntimeError
  retry
end
p made.length, made.uniq.length, made.map { |c| c.new.hi }

# one the retry comes ahead of is made once
tries = 0
begin
  tries += 1
  raise "again" if tries == 1
  Conf = Class.new do
    puts "body"
    def port = 80
  end
rescue RuntimeError
  retry
end
p Conf.new.port, Conf.name, tries

# and leaves the program's other classes made in a method as they were
def make = Class.new
a = make
p a == make, a.new.class == a
