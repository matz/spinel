# unpack / unpack1 with an offset: keyword, the format forwarded as a splat
def u1(s, *a, **k) = s.unpack1(*a, **k)
def u(s, *a, **k) = s.unpack(*a, **k)
p u1("AB", "C", offset: 1)
p u1("AB", "C")
p u("ABC", "C*", offset: 1)
p u([1, "AB"][1], "C*", offset: 1)
p u1([1, "AB"][1], "C", offset: 1)
begin
  u1("AB", offset: 1)
rescue ArgumentError => e
  p e.message
end
begin
  u1("AB", "C", "C", offset: 1)
rescue ArgumentError => e
  p e.message
end
begin
  u1("AB", 1, offset: 1)
rescue TypeError => e
  p e.message
end

class String
  unless ARGV.size > 99
    def saved_unpack1(*a, **k, &b) = unpack1(*a, **k, &b)
  end
end
p "AB".saved_unpack1("C", offset: 1)
p "AB".saved_unpack1("C")
