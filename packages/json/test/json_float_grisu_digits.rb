# JSON.generate writes a Float with the json generator's own printer (Grisu2,
# from its vendored fpconv), whose digits are not always Float#to_s's: a tie
# can round the other way, and the digits can be one longer than the shortest
# form or not the closest. Each value reads back as the same Float either way.
require "json"

# a tie: 93.677764892578125 exactly, "...812" from Float#to_s, "...813" here
tie = 93.67776489257813
# one digit longer than Float#to_s's "281.2341259717941"
longer = 281.23412597179413
vals = [tie, longer,
        -216.69107055664062,      # a negative tie
        821.3264770507812,
        3454183008863.9062,       # a tie past the 15-digit whole part
        -746134303572274.8,       # not the closest: "...274.7"
        6.557819778524774e+16,    # one digit longer, scientific
        -3.6771194141986e+17,     # "...85997e+17"
        4.1945044118064724e+141,  # a different last digit
        -3.0936709279647535e-178, # a tiny exponent
        6.801887392805333e-208]

vals.each { |v| puts "#{v} #{JSON.generate(v)}" }

# powers of two (the lower boundary a quarter ulp down), subnormals, the
# largest Floats (the end of the cached powers), and values whose last digit
# is stepped down more than once
edge = [2.0**-25, 2.0**91, 2.0**-417,
        1.294144555194722e-308, 2.0040168201583688e-308,
        Float::MAX, 1.7976931348623155e+308,
        0.0054207165197697835, 49.057247161865234]
edge.each { |v| puts "#{v} #{JSON.generate(v)} #{JSON.generate(-v)}" }

# the same values parsed at run time, through a parameter
def gen(f) = JSON.generate(f)
%w[93.67776489257813 281.23412597179413 -746134303572274.8].each { |s| puts gen(s.to_f) }

# every generator path writes the same digits
puts JSON.generate([tie, longer])
puts JSON.generate({ "a" => tie, "b" => [longer] })
puts JSON.pretty_generate({ "a" => [tie, longer] })
puts JSON.dump([tie, longer])
puts tie.to_json
puts [longer].to_json
puts JSON.dump([Float::NAN, tie, -Float::INFINITY])

# a Float written from a user #to_json
class Pt
  def initialize(x) = @x = x
  def to_json(*a) = { "x" => @x }.to_json(*a)
end
puts JSON.generate([Pt.new(tie), Pt.new(longer)])

# a Float hash key is its #to_s, not the generator's digits
puts JSON.generate({ tie => longer })

# and each reads back as the same Float
vals.each { |v| print JSON.parse(JSON.generate([v]))[0] == v, " " }
puts
