# A `break` out of a builtin's `each` that the program reopens later lands at
# its call, before and after the reopening.
def first_over_one(r)
  hit = nil
  r.each do |i|
    if i > 1
      hit = i
      break
    end
  end
  hit
end

def doubled(r) = r.each { |i| break i * 2 if i > 1 }

def ends(r) = r.each { |i| break i if i > 100 }.class

def helpers(r)
  [r.any? { |i| i > 20 }, r.all? { |i| i > 20 }, r.none? { |i| i > 50 },
   r.find { |i| i > 1 }, r.include?(42), r.first, r.first(1),
   r.take_while { |i| i < 43 }, r.find_index(43), r.one? { |i| i == 42 }]
end

def nested(r)
  out = []
  r.each do |i|
    r.each do |j|
      break if j > i
      out << [i, j]
    end
  end
  out
end

p first_over_one(1..3), doubled(1..3), ends(1..3), helpers(1..3), nested(1..2)

class Range
  def each
    yield 42
    yield 43
    :mine
  end
end

p first_over_one(1..3), doubled(1..3), ends(1..3), helpers(1..3), nested(1..2)

kept = []
keep = proc { |g| kept << g }
keep.call(1)
p kept
