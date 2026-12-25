# NameError#name of a constant read that misses, where a module of the
# program has a constant of the name
module M; X = 1; end
class Holder; end

begin
  X
rescue NameError => e
  p e.name, e.message
end
begin
  Holder::X
rescue NameError => e
  p e.name, e.message
end
begin
  self.class::X
rescue NameError => e
  p e.name
end
