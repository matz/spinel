# csv's :integer, :float and :numeric converters convert what Integer() or
# Float() accepts: hex, binary, underscored, and spaced numbers.
require "csv"
p CSV.parse_line("0x10, 7,1_000,0b11,+5", converters: :integer)
p CSV.parse_line("1_0.5, 2.5,1e3", converters: :float)
p CSV.parse_line("0x10, 7,1.5,x,,1e2", converters: :numeric)
p CSV.parse_line("12,abc,3.5", converters: :integer)
