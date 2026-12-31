require_relative "locktmp"
s = "abc".dup
p StringLock.lock(s).equal?(s)
p s.frozen?
begin
  StringLock.lock(s)
rescue RuntimeError => e
  p e.message
end
begin
  StringLock.change(s)
rescue RuntimeError => e
  p e.message
end
begin
  s << "?"
rescue RuntimeError => e
  p e.message
end
p s
p StringLock.unlock(s).equal?(s)
p StringLock.change(s)
begin
  StringLock.unlock(s)
rescue RuntimeError => e
  p e.message
end

f = "fixed".dup.freeze
begin
  StringLock.lock(f)
rescue RuntimeError => e
  p e.class
end
begin
  StringLock.unlock(f)
rescue RuntimeError => e
  p e.class
end
