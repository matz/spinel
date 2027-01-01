# spinel: gc-stress
# uniq { } and zip(array) { } on a Range whose end only the run tells: a block
# that breaks or returns reads no further than it leaves
def uniq_to(r) = r.uniq { |x| break x if x > 3; x }
def zip_to(r) = r.zip([1, 2]) { |x| break x if x[0] > 3 }
p uniq_to(1..), uniq_to(1..2), uniq_to(1..9), uniq_to(3..1), uniq_to(2...5)
p zip_to(1..), zip_to(1..2), zip_to(1..9), zip_to(3..1), zip_to(2...5)

def last = ARGV.empty? ? nil : 5
held = (1..last)
p held.uniq { |x| break x if x > 3; x }
p held.zip([1]) { |x, y| break [x, y] if x > 3 }

def returned(r)
  r.uniq { |x| return [:left, x] if x > 3; x }
end
def zip_returned(r)
  r.zip([7]) { |x, y| return [x, y] if x > 3 }
end
p returned(1..), returned(1..2), zip_returned(1..), zip_returned(1..2)

# the block's value decides, and the member is kept
def halves(r) = r.uniq { break _1 if _1 > 6; _1 / 2 }
p halves(1..5), halves(1..)
