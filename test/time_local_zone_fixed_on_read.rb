# A local Time keeps the zone it had when localtime was called or a field
# was first read; one never read follows a later change of the zone.
ENV["TZ"] = "Asia/Tokyo"
a = Time.at(1796742000)
b = Time.at(1796742000).localtime
c = Time.at(1796742000); c.hour
d = Time.at(1796742000); d.strftime("%H")
e = Time.at(1796742000).utc
f = Time.at(1796742000); f.zone
g = c + 0
ENV["TZ"] = "UTC"
puts a.strftime("%H:%M %z %Z")
puts b.strftime("%H:%M %z %Z")
puts c.strftime("%H:%M %z %Z")
puts d.strftime("%H:%M %z %Z")
puts e.strftime("%H:%M %z %Z")
p b.zone, b.utc_offset, b.hour, b.isdst
p c.dup.zone
p f.inspect
p b == a, b.to_i
p e.localtime.zone
puts g.strftime("%H:%M %z %Z")

# a zone name of any length is kept whole
ENV["TZ"] = "<ALONGZONENAMEFORTESTING>-3"
l = Time.at(1796742000); l.hour
ENV["TZ"] = "UTC"
puts l.strftime("%H:%M %z %Z")
p l.zone, l.utc_offset
