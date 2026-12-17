# A break in a when arm of a case whose value is used (assigned, passed, a ternary's arm) leaves the loop, as
# the statement case does: the integer case's C switch would take the break for its own.
r = []
i = 0
while i < 50
  x = (case i
   when 3 then break
   end)
  r << i
  i += 1
end
p r
r = []
i = 0
while i < 50
  p(case i when 3 then break when 1 then :one end)
  r << i
  i += 1
end
p r
r = []
i = 0
c = ARGV.empty?
while i < 50
  (c ? (case i when 3 then break end) : nil)
  r << i
  i += 1
end
p r
r = []
i = 0
v = loop do
  (c ? (case i when 4 then break i * 10 else nil end) : nil)
  r << i
  i += 1
end
p r, v
r = []
i = 0
while i < 10
  y = case i
      when 2 then [1, 2].each { |e| break if e == 1 }; :two
      when 5 then break
      else i
      end
  r << y
  i += 1
end
p r
