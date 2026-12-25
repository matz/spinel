# A Time reads an object as its #to_r when the object also has a #to_int, so
# the fraction of a second is kept; an object with a #to_int alone counts whole
# seconds, and one with a #to_r alone is no number of seconds.
class Exact
  def to_r = 3r / 2
  def to_int = 1
end

class Whole
  def to_int = 7
end

class NoInt
  def to_r = 3r / 2
end

class Plain
end

class Stamp < Time
end

def parts(t) = [t.to_i, t.nsec]

def try
  p parts(yield)
rescue TypeError => e
  puts "#{e.class}: #{e.message}"
end

# Time.at
try { Time.at(Exact.new) }
try { Time.at(Whole.new) }
try { Time.at(NoInt.new) }
try { Time.at(Plain.new) }
try { Time.at(Exact.new, 500) }
try { Time.at(1, Exact.new) }
try { Time.at(Exact.new, Exact.new, :millisecond) }
try { Time.at(1, Exact.new, :nsec) }
try { Time.at(3r / 2, 5, :nsec) }
try { Time.at(Exact.new, in: "+09:00") }
try { Time.at(1, Exact.new, in: "UTC") }

# + and -
try { Time.at(0) + Exact.new }
try { Time.at(9) - Exact.new }
try { Time.at(9) - Whole.new }
try { Time.at(0) + NoInt.new }
try { Time.at(0) - Plain.new }

# the same objects out of a mixed Array
[Exact.new, Whole.new, NoInt.new, Plain.new, 2, 0.5].each do |x|
  try { Time.at(x) }
  try { Time.at(1, x) }
  try { Time.at(0) + x }
  try { Time.at(9) - x }
end

# operator assignment
t = Time.at(9)
t += Exact.new
p parts(t)
t -= Exact.new
p parts(t)
x = [Exact.new, 1][0]
t += x
t -= Whole.new
p parts(t)

class Clock
  def initialize = @t = Time.at(9)
  def forward(n)
    @t += Exact.new
    @t -= n
    @t
  end
end
p parts(Clock.new.forward(Exact.new)), parts(Clock.new.forward(2))

# the seconds and the microseconds of the civil constructors
try { Time.utc(2000, 1, 1, 0, 0, Exact.new) }
try { Time.new(2000, 1, 1, 0, 0, Exact.new, "+00:00") }
try { Time.utc(2000, 1, 1, 0, 0, 0, Exact.new) }

# a Time of a subclass is still a Time
p Time.at(5) - Stamp.at(3)
p Time.at(5) - [Stamp.at(3), 1][0]
