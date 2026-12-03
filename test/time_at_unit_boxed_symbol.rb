# Time.at(sec, num, unit) with the unit Symbol held in a value of more than
# one type, or answered by a block: its scale is read at run time.
u = [:millisecond, 1][0]
p Time.at(0, 123, u).nsec
p Time.at(0, 123, [:usec, 1][0]).nsec
p Time.at(0, 123, [:microsecond, nil][0]).nsec
p Time.at(0, 123, [:nsec, "x"][0]).nsec
p Time.at(0, 123, [:nanosecond, 1][0]).nsec
p Time.at(0, 1.5, u).nsec
p Time.at(1.5, 2, [:usec, 1][0]).nsec
p Time.at(0, 1500, u).to_i
unit = [1].map { |_| :millisecond }.first
p Time.at(10, 7, unit).nsec
v = :usec
v = nil if ARGV.size > 99
p Time.at(0, 9, v).nsec
[[:foo, 1][0], [1, :x][0], [nil, 1][0], ["usec", 1][0]].each do |bad|
  begin
    Time.at(0, 1, bad)
  rescue ArgumentError => e
    p e.message
  end
end
