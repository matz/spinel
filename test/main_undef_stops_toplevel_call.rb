# A top-level undef of a top-level def takes the method away from main: a
# call after it raises, as CRuby, and a def after it makes the name again.
def hi = :one
p hi
undef hi
begin
  p hi
rescue NameError => e
  p e.class
end
begin
  p self.hi
rescue NoMethodError => e
  p e.class
end
def hi = :again
p hi

# A def made twice, then undefined.
def yo = :one
p yo
def yo = :two
p yo
undef yo
begin
  p yo
rescue NameError => e
  p e.class
end
