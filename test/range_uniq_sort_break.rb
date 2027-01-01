# A break in the block of uniq or sort on a Range.
def distinct(r)
  r.uniq do |x|
    break :big if x > 3
    x % 2
  end
end
p distinct(1..3), distinct(1..9)

def sorted(r) = r.sort { |a, b| break :over if a > 4 || b > 4; b <=> a }
p sorted(1..4), sorted(1..5)
