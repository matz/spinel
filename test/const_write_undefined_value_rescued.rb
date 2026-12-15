# A constant written a constant defined nowhere raises NameError where the
# write runs, and a rescue around it takes it (in a class body too).
class Early
  begin
    X = NOPE
    p :after
  rescue NameError => e
    p e.message
  end
end
begin
  Y = NOPE3
rescue NameError => e
  p e.message
end
begin
  Z = Object::NOPE4
  p :after
rescue NameError => e
  p e.message
end
