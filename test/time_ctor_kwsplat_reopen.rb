# A program's own singleton method of Time, in a `class ::Time` reopen,
# answers a `**hash` call of its name with the keys as they are; Time's other
# keyword constructors still take the hash as keywords.
class ::Time
  def self.now(**k) = k
end

def tw(h) = Time.now(**h)
p tw({ x: 1 })
p tw({})
def ta(h) = Time.at(0, **h)
p ta({ in: "+09:00" }).utc_offset
begin
  ta({ x: 1 })
rescue ArgumentError => e
  p e.message
end
