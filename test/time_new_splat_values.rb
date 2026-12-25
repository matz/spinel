class Time
end
fields = Comparable if ARGV.size > 99
puts Time.new(*fields).year > 2000
p Time.new(*nil).year > 2000
year = 1998
p Time.new(*year).year
def fields_for_time
  puts "fields"
  [2010, 3, 4]
end
p Time.new(*fields_for_time).day
