x = false
p (x &&= (p :skipped; nil.missing))
y = :present
y ||= (p :skipped; nil.missing)
p y

n = 3
begin
  n &&= (p :taken; nil.missing)
rescue NoMethodError => error
  p error.class
end
p n
