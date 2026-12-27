# Time.new with a splat beside other arguments lays the elements and the
# arguments out one by one, as CRuby does: the zone after six fields, the
# rest after a written year, more than one splat, a keyword after them.
six = [2001, 2, 3, 4, 5, 6]
p Time.new(*six, "+09:00")
five = [2001, 2, 3, 4, 5]
rest = [2, 3]
p Time.new(2001, *rest).day
p Time.utc(2001, *rest).day
p Time.utc(*five).min
p((Time.utc(*five, 9).sec rescue $!))
p((Time.new(*five, 9).sec rescue $!))
p((Time.new(*rest, *rest).sec rescue $!))
def fields_of(n)
  puts "f#{n}"
  [n, 2]
end
p Time.new(*fields_of(2001), 3, *[4, 5], 6, "+09:00")
p Time.new(*six, in: "+02:00")
p Time.new(2001, *rest, in: "+02:00")
begin
  Time.new(*six, "+09:00", 1)
rescue ArgumentError => e
  puts e.message
end
p Time.new(*[nil], *rest) rescue puts $!.message
p Time.local(*five, 9).sec, Time.gm(2001, *rest).to_a.size, Time.at(0, *[5]).usec
