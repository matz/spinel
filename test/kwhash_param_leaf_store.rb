# A store into what a call answers, where a class's method of the name
# answers its own parameter: braceless keywords are a Hash that call
# makes, so no other caller's Hash takes the store
class Blank
  def merge(other) = other
end

class Seeded
  def merge(other = { seed: 1 }) = other
end

def join(held, attributes) = held.merge(attributes)

def late(held)
  made = held.merge(b: 1)
  made = nil if ARGV.size > 99
  made["late"] = 1
  made
end

def bare(held)
  made = held.merge
  made = nil if ARGV.size > 99
  made["bare"] = 1
  made
end

p Blank.new.merge(1)
helds = [{ room: 3 }, Blank.new, 4]
p join(helds[0], { a: 1 }.select { |_, v| v > 0 })
p late(helds[0])
p bare(helds[0])
p helds[0]
p bare([Seeded.new, { room: 3 }, 4][0])
p Seeded.new.merge
