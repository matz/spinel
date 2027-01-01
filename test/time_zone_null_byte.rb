# A zone String with a null byte is no offset: Time.at, Time.new, getlocal and localtime raise ArgumentError.
def t
  p yield.utc_offset
rescue ArgumentError => e
  puts e.message
end

zone = "+05:45"
utc = "UTC\0junk"
offset = "+05:45\0junk"
boxed = [offset, 1].first
t { Time.at(0, in: zone) }
t { Time.at(0, in: utc) }
t { Time.at(0, in: offset) }
t { Time.at(0, in: boxed) }
t { Time.new(2000, 1, 1, 0, 0, 0, offset) }
t { Time.new(2000, 1, 1, 0, 0, 0, in: "Z\0") }
t { Time.at(0).getlocal(offset) }
t { Time.at(0).localtime(utc) }
