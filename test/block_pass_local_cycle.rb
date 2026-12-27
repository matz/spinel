# locals that are written from each other, forwarded with &: the compile ends
q2 = nil
pr = q2
if ARGV.empty?
  pr = q2
end
pr, w = nil, 1
p({ a: 1 }.map(&pr).class)
q2 = pr
p w, q2
def go(pr)
  case ARGV.size
  when 0 then pr = [proc { |x| x + 1 }, nil][0]
  else pr = pr
    pr = pr
  end
  p [1].map(&pr)
end
go(nil)
