# The date package's start check is a warn(uplevel:) behind Date.new, so a
# call to new needs a frame's line. Range#to_set over Dates is written with
# calls to new of the compiler's own, which have no line of the program's;
# they compile, with no frame line, where they were refused.
require "date"
require "set"

days = Date.new(2024, 1, 1)..Date.new(2024, 1, 5)
p days.to_set.size
p Date.new(2024, 2, 29).to_s
