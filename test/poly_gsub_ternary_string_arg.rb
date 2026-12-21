# A poly receiver's gsub whose replacement is a ternary of a literal and a String local:
# the argument runs ahead into a byte temp, and a stale handle mark on its number made it read as a handle.
def pick(flag)
  flag ? "%n USD" : :sym
end

def fmt(fmt, amount)
  fmt.gsub("%n", amount.empty? ? "x" : amount)
end

def fmt_slice(fmt, amount)
  fmt.gsub("%n", amount.start_with?("-") ? amount[1, amount.length - 1].to_s : amount)
end

puts fmt(pick(true), "-12")
puts fmt(pick(true), "")
puts fmt_slice(pick(true), "-12")
puts fmt_slice(pick(true), "12")
