# a program's own Time.at takes the keywords it names
class Time
  def self.at(t, foo: 0, **rest) = [t, foo, rest]
end
p Time.at(1, foo: 2)
p Time.at(1, foo: 2, bar: 3)
p Time.at(1, in: "UTC", foo: 2)
begin
  Time.now(foo: 1)
rescue ArgumentError => e
  puts e.message
end
