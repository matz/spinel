# A keyword written beside `**h` on Time.at, Time.now and Time.new: h is
# evaluated, in order, and a later key takes the earlier one's place.
def t(x) = (puts "t #{x}"; x)
def n(x) = (puts "n #{x}"; x)

p Time.at(0, in: "UTC", **t({}))
p Time.at(n(0), in: n("UTC"), **t({}))
p Time.at(0, in: "UTC", **t({in: "+09:00"}))
p Time.at(0, **t({in: "+09:00"}), in: "UTC")
p Time.at(0, 1, in: "UTC", **t({})).usec
p Time.now(in: "+02:00", **t({})).utc_offset
p Time.new(2000, in: "+02:00", **t({}))
p Time.new(2000, 3, 4, in: "UTC", **t({precision: 1}))
h = {}
p Time.at(0, in: "UTC", **h)
begin
  Time.at(0, in: "UTC", **t({zone: 1}))
rescue ArgumentError => e
  puts e.message
end
