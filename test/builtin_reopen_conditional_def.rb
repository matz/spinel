# A def under a run-time condition in a reopened Regexp, Proc, Rational or
# Complex: the method answers once its branch ran, and the condition runs
# in the class body, with its self and its constants.
class Regexp
  FLAG = ARGV.size < 100
  if FLAG then def desc = "re #{source}" end
end
p(/a/.desc)

class Regexp
  if ARGV.size > 100 then def never = 1 end
end
begin
  p(/a/.never)
rescue NoMethodError => e
  puts "none: #{e.message}"
end

class Proc
  if self == Proc
    def tag(x) = "proc #{x}"
  else
    def tag(x) = "other #{x}"
  end
end
p(proc {}.tag(3))

class Rational
  unless ARGV.size > 100
    def half = self / 2
  end
end
p(3r.half)

class Complex
  case ARGV.size
  when 0 then def mag2 = real * real + imaginary * imaginary
  else def mag2 = 0
  end
end
p(Complex(3, 4).mag2)

class Regexp
  r = if ARGV.size < 100 then def twice = source * 2 end
  p r
end
p(/ab/.twice)

# a name the builtin has, under a condition that ran and one that did not
class Regexp
  if ARGV.size < 100 then def casefold? = :mine end
  if ARGV.size > 100 then def options = :mine end
end
p(/a/.casefold?)
p(/a/i.options)

# a def under a `case`, of a builtin's name and of a new one
class Regexp
  case ARGV.size
  when 5 then def source = :mine
  when 0 then def kind = :re
  end
end
p(/a/.source)
p(/a/.kind)
class Proc
  case ARGV.size
  when 0 then def arity = 99
  end
end
p(proc { |a| }.arity)

require "date"
class Date
  if ARGV.size < 100 then def tomorrow = self + 1 end
end
p(Date.new(2026, 12, 23).tomorrow.day)
